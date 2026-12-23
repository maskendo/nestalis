// The nesting engine for the web interface (apps/webui): the engine alone, compiled to
// WebAssembly with Embind, meant to run in a Web Worker. Everything goes in and out as plain
// JavaScript objects in millimetres; shapes are flat Float64Arrays [x0, y0, x1, y1, ...].
//
//   version ()                       -> "0.7.0"
//   postprocessors ()                -> [{id, name, description, extension}]
//   importFile (name, Uint8Array)    -> {parts: [{id, copies, outer, holes, marks}], error, openContours, unitToMm}
//   nest (request, callback)         -> solution; callback ("progress", {done, total}) and
//                                       callback ("improved", solution) while it works
//   cut (request)                    -> {sheets: [{seconds, cutLength, rapidLength, pierces, contours}],
//                                       program, extension, seconds, cost}
//   sheetDxf ({..., index})        -> the layout of sheet `index` as a DXF file (text)
//
// A solution: {items: [{part, sheet, x, y, rot}], sheets, unplaced: [part], density, utilization,
// usedWidth, evaluations}. A placed part is its shape turned `rot` degrees about the origin
// (x' = x cos - y sin, y' = x sin + y cos) and then moved by (x, y), as NestingSolver::placedShape.

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <nestalis/Config.hpp>
#include <nestalis/CutPlan.hpp>
#include <nestalis/Geometry.hpp>
#include <nestalis/NestingSolver.hpp>
#include <nestalis/PostProcessor.hpp>
#include <nestalis/io/DxfImport.hpp>
#include <nestalis/io/SvgParser.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>

#ifndef NESTALIS_VERSION_STRING
#define NESTALIS_VERSION_STRING "dev"
#endif

using emscripten::val;
using namespace nestalis;

namespace
{
constexpr double kScale = static_cast<double> (Config::SCALE);

i64 toInternal (double mm) { return static_cast<i64> (std::llround (mm * kScale)); }

val ringToJs (const Ring &ring)
{
   std::vector<double> flat;
   flat.reserve (ring.size () * 2);
   for (const Point &p : ring) {
      flat.push_back (static_cast<double> (p.x) / kScale);
      flat.push_back (static_cast<double> (p.y) / kScale);
   }
   val out = val::global ("Float64Array").new_ (flat.size ());
   out.call<void> ("set", val (emscripten::typed_memory_view (flat.size (), flat.data ())));
   return out;
}

Ring ringFromJs (const val &v)
{
   const std::vector<double> flat = emscripten::convertJSArrayToNumberVector<double> (v);
   Ring ring;
   ring.reserve (flat.size () / 2);
   for (size_t i = 0; i + 1 < flat.size (); i += 2) {
      ring.push_back ({toInternal (flat[i]), toInternal (flat[i + 1])});
   }
   return ring;
}

double number (const val &obj, const char *key, double fallback)
{
   const val v = obj[key];
   return v.isNumber () ? v.as<double> () : fallback;
}

bool flag (const val &obj, const char *key, bool fallback)
{
   const val v = obj[key];
   return v.isTrue () ? true : (v.isFalse () ? false : fallback);
}

std::string text (const val &obj, const char *key, const std::string &fallback = {})
{
   const val v = obj[key];
   return v.isString () ? v.as<std::string> () : fallback;
}

val partToJs (const Part &p)
{
   val o = val::object ();
   o.set ("id", p.id);
   o.set ("copies", p.copies);
   o.set ("outer", ringToJs (p.shape.outer));
   val holes = val::array ();
   for (const Ring &h : p.shape.holes) {
      holes.call<void> ("push", ringToJs (h));
   }
   o.set ("holes", holes);
   val marks = val::array ();
   for (const Ring &m : p.marks) {
      marks.call<void> ("push", ringToJs (m));
   }
   o.set ("marks", marks);
   return o;
}

Part partFromJs (const val &v, size_t index)
{
   Part p;
   p.id = text (v, "id", "part" + std::to_string (index + 1));
   p.copies = std::max (0, static_cast<int> (number (v, "copies", 1)));
   p.shape.outer = ringFromJs (v["outer"]);
   const val holes = v["holes"];
   if (!holes.isUndefined () && !holes.isNull ()) {
      const int n = holes["length"].as<int> ();
      for (int i = 0; i < n; ++i) {
         p.shape.holes.push_back (ringFromJs (holes[i]));
      }
   }
   const val marks = v["marks"];
   if (!marks.isUndefined () && !marks.isNull ()) {
      const int n = marks["length"].as<int> ();
      for (int i = 0; i < n; ++i) {
         p.marks.push_back (ringFromJs (marks[i]));
      }
   }
   p.filler = flag (v, "filler", false);
   p.urgent = flag (v, "urgent", false);
   const val rot = v["rotations"];
   if (rot.isArray ()) {
      p.rotations = emscripten::convertJSArrayToNumberVector<double> (rot);
   }
   return p;
}

std::vector<Part> partsFromJs (const val &arr)
{
   std::vector<Part> parts;
   const int n = arr["length"].as<int> ();
   parts.reserve (static_cast<size_t> (n));
   for (int i = 0; i < n; ++i) {
      parts.push_back (partFromJs (arr[i], static_cast<size_t> (i)));
   }
   return parts;
}

Bin binFromJs (const val &sheet)
{
   const double w = number (sheet, "width", 3000.0);
   const double h = number (sheet, "height", 1500.0);
   Polygon box;
   box.outer = {{0, 0}, {toInternal (w), 0}, {toInternal (w), toInternal (h)}, {0, toInternal (h)}};
   Geometry::normalize (box);
   return Bin {"sheet", std::move (box), 1};
}

val solutionToJs (const Solution &s)
{
   val o = val::object ();
   val items = val::array ();
   for (const SolutionItem &it : s.placements) {
      val i = val::object ();
      i.set ("part", it.partIndex);
      i.set ("sheet", it.binIndex);
      i.set ("x", static_cast<double> (it.tx) / kScale);
      i.set ("y", static_cast<double> (it.ty) / kScale);
      i.set ("rot", it.rotationDeg);
      items.call<void> ("push", i);
   }
   o.set ("items", items);
   val unplaced = val::array ();
   for (int u : s.unplaced) {
      unplaced.call<void> ("push", u);
   }
   o.set ("unplaced", unplaced);
   val fillers = val::array ();
   for (int u : s.fillersLeft) {
      fillers.call<void> ("push", u);
   }
   o.set ("fillersLeft", fillers);
   o.set ("sheets", s.binsUsed);
   o.set ("density", s.density);
   o.set ("utilization", s.utilization);
   o.set ("usedWidth", s.usedWidth);
   o.set ("evaluations", s.evaluations);
   o.set ("cancelled", s.cancelled);
   return o;
}

// ------------------------------------------------------------------------------------------- API

std::string version () { return NESTALIS_VERSION_STRING; }

val postprocessors ()
{
   val out = val::array ();
   for (const PostProcessor &p : PostProcessor::builtIns ()) {
      val o = val::object ();
      o.set ("id", p.id);
      o.set ("name", p.name);
      o.set ("description", p.description);
      o.set ("extension", p.extension);
      out.call<void> ("push", o);
   }
   return out;
}

std::string lower (std::string s)
{
   std::transform (s.begin (), s.end (), s.begin (), [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });
   return s;
}

val importFile (const std::string &name, const val &bytes)
{
   val result = val::object ();
   val parts = val::array ();
   const std::vector<unsigned char> data = emscripten::convertJSArrayToNumberVector<unsigned char> (bytes);
   const std::string lname = lower (name);
   const size_t dot = name.find_last_of ('.');
   const size_t slash = name.find_last_of ("/\\");
   const size_t from = slash == std::string::npos ? 0 : slash + 1;
   const std::string base = name.substr (from, dot == std::string::npos || dot < from ? std::string::npos : dot - from);
   std::string error;
   try {
      if (lname.size () > 4 && lname.compare (lname.size () - 4, 4, ".dxf") == 0) {
         const std::string path = "/tmp/import.dxf";
         {
            std::ofstream f (path, std::ios::binary);
            f.write (reinterpret_cast<const char *> (data.data ()), static_cast<std::streamsize> (data.size ()));
         }
         const DxfImportResult r = DxfImport::fromFile (path, base);
         std::remove (path.c_str ());
         error = r.error;
         for (const Part &p : r.parts) {
            parts.call<void> ("push", partToJs (p));
         }
         result.set ("openContours", r.openContours);
         result.set ("blocks", r.blocks);
         result.set ("unitToMm", r.unitToMm);
      } else if (lname.size () > 4 && lname.compare (lname.size () - 4, 4, ".svg") == 0) {
         std::vector<Part> list = SvgParser::loadPartsFromString (std::string (data.begin (), data.end ()));
         int n = 0;
         for (Part &p : list) {
            if (p.id.empty ()) {
               p.id = base + "_" + std::to_string (++n);
            }
            parts.call<void> ("push", partToJs (p));
         }
      } else {
         error = "unsupported";
      }
   } catch (const std::exception &e) {
      error = e.what ();
   } catch (...) {
      error = "unreadable";
   }
   result.set ("parts", parts);
   result.set ("error", error);
   return result;
}

val nest (const val &request, const val &callback)
{
   const std::vector<Part> parts = partsFromJs (request["parts"]);
   const Bin bin = binFromJs (request["sheet"]);
   NestConfig config;
   config.spacing = toInternal (number (request, "spacing", 5.0));
   config.margin = toInternal (number (request, "margin", 10.0));
   std::vector<double> angles {0.0, 90.0, 180.0, 270.0};
   if (request["rotations"].isArray ()) {
      angles = emscripten::convertJSArrayToNumberVector<double> (request["rotations"]);
      if (angles.empty ()) {
         angles = {0.0};
      }
   }
   config.rotations = RotationPolicy::discrete (angles);
   config.timeLimitSec = std::max (0.0, number (request, "seconds", 0.0));
   config.seed = static_cast<unsigned> (number (request, "seed", 1));
   config.threads = static_cast<int> (number (request, "threads", 0));
   config.maxBins = static_cast<int> (number (request, "maxSheets", 0));
   const bool report = callback.typeOf ().as<std::string> () == "function";
   if (report) {
      config.onProgress = [&callback] (int done, int total) {
         val p = val::object ();
         p.set ("done", done);
         p.set ("total", total);
         callback (std::string ("progress"), p);
         return true;
      };
      config.onImproved = [&callback] (const Solution &s, int step) {
         val sol = solutionToJs (s);
         sol.set ("step", step);
         callback (std::string ("improved"), sol);
      };
      config.onGeneration = [&callback] (int generation, int total) {
         val p = val::object ();
         p.set ("generation", generation);
         p.set ("total", total);
         callback (std::string ("generation"), p);
      };
   }
   const Solution s = NestingSolver::solve (parts, bin, config);
   return solutionToJs (s);
}

/// The placed shapes, sheet by sheet, and for each the index of its item in the solution.
std::vector<std::vector<Polygon>> placedBySheet (const std::vector<Part> &parts, const val &items, int sheets,
                                                 std::vector<std::vector<int>> *index)
{
   std::vector<std::vector<Polygon>> out (static_cast<size_t> (std::max (0, sheets)));
   if (index) {
      index->assign (out.size (), {});
   }
   const int n = items["length"].as<int> ();
   for (int i = 0; i < n; ++i) {
      const val it = items[i];
      const int part = static_cast<int> (number (it, "part", -1));
      const int sheet = static_cast<int> (number (it, "sheet", -1));
      if (part < 0 || part >= static_cast<int> (parts.size ()) || sheet < 0 || sheet >= sheets) {
         continue;
      }
      SolutionItem item;
      item.partIndex = part;
      item.binIndex = sheet;
      item.rotationDeg = number (it, "rot", 0.0);
      item.tx = toInternal (number (it, "x", 0.0));
      item.ty = toInternal (number (it, "y", 0.0));
      out[static_cast<size_t> (sheet)].push_back (NestingSolver::placedShape (parts[static_cast<size_t> (part)], item));
      if (index) {
         (*index)[static_cast<size_t> (sheet)].push_back (part);
      }
   }
   return out;
}

CutParams paramsFromJs (const val &p)
{
   CutParams c;
   if (p.isUndefined () || p.isNull ()) {
      return c;
   }
   c.feed = number (p, "feed", c.feed);
   c.rapid = number (p, "rapid", c.rapid);
   c.pierceSeconds = number (p, "pierceSeconds", c.pierceSeconds);
   c.leadIn = number (p, "leadIn", c.leadIn);
   c.costPerHour = number (p, "costPerHour", c.costPerHour);
   c.kerf = number (p, "kerf", c.kerf);
   c.tabs = static_cast<int> (number (p, "tabs", c.tabs));
   c.power = static_cast<int> (number (p, "power", c.power));
   c.commonLine = flag (p, "commonLine", c.commonLine);
   return c;
}

val cut (const val &request)
{
   const std::vector<Part> parts = partsFromJs (request["parts"]);
   const val sheet = request["sheet"];
   const double width = number (sheet, "width", 3000.0);
   const double height = number (sheet, "height", 1500.0);
   const int sheets = static_cast<int> (number (request, "sheets", 1));
   std::vector<std::vector<int>> index;
   const std::vector<std::vector<Polygon>> shapes = placedBySheet (parts, request["items"], sheets, &index);
   CutParams params = paramsFromJs (request["params"]);
   params.leadIn = std::max (0.0, std::min (params.leadIn, number (request, "spacing", params.leadIn)));
   const CutPoint home {0.0, height};
   std::vector<CutSheetPlan> plans;
   val out = val::object ();
   val list = val::array ();
   double seconds = 0.0;
   for (const std::vector<Polygon> &s : shapes) {
      plans.push_back (CutPlanner::plan (s, params, home));
      const CutSheetPlan &p = plans.back ();
      seconds += p.seconds;
      val o = val::object ();
      o.set ("seconds", p.seconds);
      o.set ("cutLength", p.cutLength);
      o.set ("rapidLength", p.rapidLength);
      o.set ("pierces", p.pierces);
      o.set ("contours", static_cast<int> (p.contours.size ()));
      list.call<void> ("push", o);
   }
   out.set ("sheets", list);
   out.set ("seconds", seconds);
   out.set ("cost", seconds / 3600.0 * params.costPerHour);
   const std::string postId = text (request, "post");
   if (!postId.empty ()) {
      const PostProcessor &post = PostProcessor::byId (postId);
      std::vector<std::vector<std::string>> names (shapes.size ());
      for (size_t s = 0; s < index.size (); ++s) {
         for (int part : index[s]) {
            names[s].push_back (parts[static_cast<size_t> (part)].id);
         }
      }
      PostProcessor::JobInfo info;
      info.material = text (request, "material");
      info.thickness = number (request, "thickness", 0.0);
      info.sheetWidth = width;
      info.sheetHeight = height;
      info.totalSheets = static_cast<int> (plans.size ());
      info.date = text (request, "date");
      std::vector<CutSheetPlan> program = plans;
      if (post.machineKerf && params.kerf > 0.0) {
         CutParams exact = params;
         exact.kerf = 0.0;
         program.clear ();
         for (const std::vector<Polygon> &s : shapes) {
            program.push_back (CutPlanner::plan (s, exact, home));
         }
      }
      out.set ("program", post.write (program, params, height, text (request, "title", "Nestalis"), &names, &info));
      out.set ("extension", post.extension);
   }
   return out;
}

val cutPaths (const val &request)
{
   // The cutting order of one sheet, for the view: each contour's path, in order.
   const std::vector<Part> parts = partsFromJs (request["parts"]);
   const double height = number (request["sheet"], "height", 1500.0);
   const int sheet = static_cast<int> (number (request, "index", 0));
   const std::vector<std::vector<Polygon>> shapes = placedBySheet (parts, request["items"], sheet + 1, nullptr);
   CutParams params = paramsFromJs (request["params"]);
   params.leadIn = std::max (0.0, std::min (params.leadIn, number (request, "spacing", params.leadIn)));
   const CutSheetPlan plan = CutPlanner::plan (shapes.empty () ? std::vector<Polygon> {} : shapes.back (), params, {0.0, height});
   val out = val::array ();
   for (const CutContour &c : plan.contours) {
      std::vector<double> flat;
      for (const CutPoint &p : c.path) {
         flat.push_back (p.x);
         flat.push_back (p.y);
      }
      val a = val::global ("Float64Array").new_ (flat.size ());
      a.call<void> ("set", val (emscripten::typed_memory_view (flat.size (), flat.data ())));
      out.call<void> ("push", a);
   }
   return out;
}

std::string sheetDxf (const val &request)
{
   const std::vector<Part> parts = partsFromJs (request["parts"]);
   const double height = number (request["sheet"], "height", 1500.0);
   const double width = number (request["sheet"], "width", 3000.0);
   const int sheet = static_cast<int> (number (request, "index", 0));
   const std::vector<std::vector<Polygon>> shapes = placedBySheet (parts, request["items"], sheet + 1, nullptr);
   DxfWriter dxf;
   dxf.addLayer ("SHEET", 8);
   dxf.addLayer ("CUT", 7);
   dxf.addLayer ("HOLES", 3);
   // Y up, as in CAD: the layout has Y down.
   auto pts = [height] (const Ring &r) {
      std::vector<std::pair<double, double>> v;
      v.reserve (r.size ());
      for (const Point &p : r) {
         v.emplace_back (static_cast<double> (p.x) / kScale, height - static_cast<double> (p.y) / kScale);
      }
      return v;
   };
   dxf.addPolyline ("SHEET", {{0.0, 0.0}, {width, 0.0}, {width, height}, {0.0, height}});
   if (!shapes.empty ()) {
      for (const Polygon &p : shapes.back ()) {
         dxf.addPolyline ("CUT", pts (p.outer));
         for (const Ring &h : p.holes) {
            dxf.addPolyline ("HOLES", pts (h));
         }
      }
   }
   return dxf.str ();
}
} // namespace

EMSCRIPTEN_BINDINGS (nestalis_engine)
{
   emscripten::function ("version", &version);
   emscripten::function ("postprocessors", &postprocessors);
   emscripten::function ("importFile", &importFile);
   emscripten::function ("nest", &nest);
   emscripten::function ("cut", &cut);
   emscripten::function ("cutPaths", &cutPaths);
   emscripten::function ("sheetDxf", &sheetDxf);
}
