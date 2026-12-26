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
//   sheetDxf ({..., index})        -> the layout of sheet `index`
//   sheetPlan ({..., index})       -> the cutting of sheet `index`, for the simulation: contours
//                                     (path, cutting flags, item) and steps (kind, from, to, t0, t1)
//   cutTables () / cutSetting ({table | tableId, material, thickness}): the cutting tables, and
//                                     what one gives for a material and thickness
//   checkParts ({parts, sheet, margin, thickness, kerf, rotations}) -> per part, what may not cut well
//   regions ({rings, nonZero, simplify, smooth, reach, minArea}) -> clean parts from loose contours
//   traceImage ({mask, width, height, mmPerPixel, smooth})       -> parts from a picture
//   postDefinition (id)             -> a postprocessor as JSON-able object (the desktop's file format)
//   layoutReset / layoutMove / layoutAdd / layoutRemove / layoutFill / layoutState: placing parts
//                                     by hand (ManualLayout, as in the desktop program): every
//                                     move goes to the nearest free place. as a DXF file (text)
//
// A solution: {items: [{part, sheet, x, y, rot}], sheets, unplaced: [part], density, utilization,
// usedWidth, evaluations}. A placed part is its shape turned `rot` degrees about the origin
// (x' = x cos - y sin, y' = x sin + y cos) and then moved by (x, y), as NestingSolver::placedShape.

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <nestalis/Config.hpp>
#include <nestalis/CutPlan.hpp>
#include <nestalis/CutTable.hpp>
#include <nestalis/Geometry.hpp>
#include <nestalis/NestingSolver.hpp>
#include <nestalis/Outline.hpp>
#include <nestalis/PartCheck.hpp>
#include <nestalis/Placement.hpp>
#include <nestalis/PostProcessor.hpp>
#include <nestalis/io/DxfImport.hpp>
#include <nestalis/io/SvgParser.hpp>

#include "ManualLayout.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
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
   if (!p.bendAngles.empty ()) {
      o.set ("bends", val::array (p.bendAngles));
   }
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
   Geometry::normalize (p.shape); // the outline one way round and the holes the other, however drawn
   const val marks = v["marks"];
   if (!marks.isUndefined () && !marks.isNull ()) {
      const int n = marks["length"].as<int> ();
      for (int i = 0; i < n; ++i) {
         p.marks.push_back (ringFromJs (marks[i]));
      }
   }
   if (v["bends"].isArray ()) {
      p.bendAngles = emscripten::convertJSArrayToNumberVector<double> (v["bends"]);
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
   // The zones to keep free ({x, y, w, h}) are holes of the sheet: cut to it, merged, and wound
   // the other way round from its outline (as SheetZones in the desktop program).
   const val zones = sheet["zones"];
   if (zones.isArray ()) {
      const i64 W = toInternal (w), H = toInternal (h);
      std::vector<Polygon> rects;
      const int n = zones["length"].as<int> ();
      for (int i = 0; i < n; ++i) {
         const double x = number (zones[i], "x", 0.0), y = number (zones[i], "y", 0.0);
         const i64 x0 = std::clamp<i64> (toInternal (x), 0, W), x1 = std::clamp<i64> (toInternal (x + number (zones[i], "w", 0.0)), 0, W);
         const i64 y0 = std::clamp<i64> (toInternal (y), 0, H), y1 = std::clamp<i64> (toInternal (y + number (zones[i], "h", 0.0)), 0, H);
         if (x1 > x0 && y1 > y0) {
            Polygon r;
            r.outer = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
            rects.push_back (std::move (r));
         }
      }
      if (!rects.empty ()) {
         for (const Polygon &m : Placement::unite (rects)) {
            Ring hole = m.outer;
            long double twice = 0.0L;
            for (size_t i = 0; i + 1 < hole.size (); ++i) {
               twice += static_cast<long double> (hole[i].x) * hole[i + 1].y - static_cast<long double> (hole[i + 1].x) * hole[i].y;
            }
            if (twice > 0.0L) {
               std::reverse (hole.begin (), hole.end ());
            }
            box.holes.push_back (std::move (hole));
         }
      }
   }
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
                                                 std::vector<std::vector<int>> *index, std::vector<std::vector<int>> *itemOf = nullptr)
{
   std::vector<std::vector<Polygon>> out (static_cast<size_t> (std::max (0, sheets)));
   if (index) {
      index->assign (out.size (), {});
   }
   if (itemOf) {
      itemOf->assign (out.size (), {});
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
      if (itemOf) {
         (*itemOf)[static_cast<size_t> (sheet)].push_back (i);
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
   c.tabWidth = number (p, "tabWidth", c.tabWidth);
   c.tabMinSize = number (p, "tabMinSize", c.tabMinSize);
   c.order = static_cast<CutOrder> (std::clamp (static_cast<int> (number (p, "order", 0)), 0, 2));
   c.sheetChange = number (p, "sheetChange", c.sheetChange);
   c.markHolesBelow = number (p, "markHolesBelow", c.markHolesBelow);
   c.overcut = number (p, "overcut", c.overcut);
   c.entryOnEdges = flag (p, "entryOnEdges", c.entryOnEdges);
   c.leadArc = flag (p, "leadArc", c.leadArc);
   c.leadOut = number (p, "leadOut", c.leadOut);
   c.cornerLoop = number (p, "cornerLoop", c.cornerLoop);
   c.markFeed = number (p, "markFeed", c.markFeed);
   c.markPower = static_cast<int> (number (p, "markPower", c.markPower));
   c.gas = text (p, "gas");
   c.gasPressure = number (p, "gasPressure", c.gasPressure);
   c.headShield = flag (p, "headShield", c.headShield);
   c.slatPitch = number (p, "slatPitch", c.slatPitch);
   c.slatsAlongX = flag (p, "slatsAlongX", c.slatsAlongX);
   return c;
}

/// What goes with the parts on every sheet: the line that frees the remnant, the skeleton in
/// pieces, and what is engraved (request.extras: {remnants: [x or -1 per sheet], skeletonStep};
/// request.strokes: per sheet, the engraved strokes). As MainWindow::planFor in the desktop program.
struct Extras {
   std::vector<double> remnants;
   double skeletonStep {0.0};
   double spacing {0.0};
   std::vector<std::vector<std::vector<CutPoint>>> strokes;
   Bin bin;

   explicit Extras (const val &request) : spacing (number (request, "spacing", 0.0)), bin (binFromJs (request["sheet"]))
   {
      const val e = request["extras"];
      if (!e.isUndefined () && !e.isNull ()) {
         if (e["remnants"].isArray ()) {
            remnants = emscripten::convertJSArrayToNumberVector<double> (e["remnants"]);
         }
         skeletonStep = number (e, "skeletonStep", 0.0);
      }
      const val bySheet = request["strokes"];
      if (bySheet.isArray ()) {
         const int n = bySheet["length"].as<int> ();
         for (int s = 0; s < n; ++s) {
            std::vector<std::vector<CutPoint>> list;
            const int m = bySheet[s]["length"].as<int> ();
            for (int k = 0; k < m; ++k) {
               const std::vector<double> flat = emscripten::convertJSArrayToNumberVector<double> (bySheet[s][k]);
               std::vector<CutPoint> stroke;
               for (size_t i = 0; i + 1 < flat.size (); i += 2) {
                  stroke.push_back ({flat[i], flat[i + 1]});
               }
               if (stroke.size () >= 2) {
                  list.push_back (std::move (stroke));
               }
            }
            strokes.push_back (std::move (list));
         }
      }
   }

   CutSheetPlan plan (const std::vector<Polygon> &shapes, size_t sheet, const CutParams &params, CutPoint home) const
   {
      CutSheetPlan out = CutPlanner::plan (shapes, params, home);
      if (shapes.empty ()) {
         return out;
      }
      const Box box = Geometry::boundingBox (bin.boundary.outer);
      const double remnant = sheet < remnants.size () ? remnants[sheet] : -1.0;
      if (skeletonStep > 0.0) {
         const double clearance = std::max (spacing / 2.0, params.kerf);
         Box area = box;
         i64 end = box.min_x;
         for (const Polygon &p : shapes) {
            end = std::max (end, Geometry::boundingBox (p.outer).max_x);
         }
         area.max_x = std::min (box.max_x, remnant >= 0.0 ? toInternal (remnant) : end + toInternal (clearance));
         std::vector<Polygon> obstacles = shapes;
         for (const Ring &h : bin.boundary.holes) {
            Polygon z;
            z.outer = h;
            Geometry::normalize (z);
            obstacles.push_back (std::move (z));
         }
         for (const auto &[a, b] : CutPlanner::skeletonCuts (obstacles, area, skeletonStep, clearance)) {
            CutPlanner::appendLine (out, a, b, params, home, -2);
         }
      }
      if (remnant >= 0.0) {
         CutPlanner::appendLine (out, {remnant, box.min_y / kScale}, {remnant, box.max_y / kScale}, params, home);
      }
      if (sheet < strokes.size () && !strokes[sheet].empty ()) {
         CutPlanner::prependMarks (out, strokes[sheet], params, home);
      }
      return out;
   }
};

/// The program's comments in the page's language: {English text: translation}.
void setComments (const val &request)
{
   const val words = request["comments"];
   std::map<std::string, std::string> dict;
   if (!words.isUndefined () && !words.isNull () && words.typeOf ().as<std::string> () == "object") {
      const val keys = val::global ("Object").call<val> ("keys", words);
      const int n = keys["length"].as<int> ();
      for (int i = 0; i < n; ++i) {
         const std::string k = keys[i].as<std::string> ();
         if (words[k].isString ()) {
            dict[k] = words[k].as<std::string> ();
         }
      }
   }
   if (dict.empty ()) {
      setCommentTranslator ({});
      return;
   }
   setCommentTranslator ([dict] (const std::string &text) {
      const auto it = dict.find (text);
      return it == dict.end () ? text : it->second;
   });
}

// A postprocessor as the desktop program writes it in its files (the same names), so the ones of
// one's own go from one to the other.
val linesToJs (const std::vector<std::string> &v)
{
   val a = val::array ();
   for (const std::string &s : v) {
      a.call<void> ("push", s);
   }
   return a;
}

std::vector<std::string> linesFromJs (const val &v, const std::vector<std::string> &fallback)
{
   if (!v.isArray ()) {
      return fallback;
   }
   std::vector<std::string> out;
   const int n = v["length"].as<int> ();
   for (int i = 0; i < n; ++i) {
      if (v[i].isString ()) {
         out.push_back (v[i].as<std::string> ());
      }
   }
   return out;
}

val postToJs (const PostProcessor &p)
{
   val o = val::object ();
   o.set ("id", p.id);
   o.set ("nombre", p.name);
   o.set ("descripcion", p.description);
   o.set ("extension", p.extension);
   o.set ("dialecto", std::string (p.dialect == PostProcessor::Dialect::Hpgl ? "hpgl" : p.dialect == PostProcessor::Dialect::Dxf ? "dxf" : p.dialect == PostProcessor::Dialect::Essi ? "essi" : "iso"));
   o.set ("numerosDeLinea", p.lineNumbers);
   o.set ("lineaInicio", p.lineStart);
   o.set ("lineaPaso", p.lineStep);
   o.set ("comentarioAbre", p.commentOpen);
   o.set ("comentarioCierra", p.commentClose);
   o.set ("soloAscii", p.asciiComments);
   o.set ("decimales", p.decimals);
   o.set ("quitarCeros", p.trimZeros);
   o.set ("dosCifras", p.twoDigitCodes);
   o.set ("invertirY", p.flipY);
   o.set ("inicio", linesToJs (p.programStart));
   o.set ("preparacion", linesToJs (p.setup));
   o.set ("fin", linesToJs (p.programEnd));
   o.set ("numeroPrograma", p.programNumber);
   o.set ("encender", p.beamOn);
   o.set ("apagar", p.beamOff);
   o.set ("potenciaMaxima", p.powerScale);
   o.set ("grabar", p.markOn);
   o.set ("trasGrabar", p.afterMarks);
   o.set ("pausaPerforar", p.pierceDwell);
   o.set ("pausa", p.dwell);
   o.set ("arcos", p.arcs);
   o.set ("toleranciaArcos", p.arcTolerance);
   o.set ("compensacionMaquina", p.machineKerf);
   o.set ("compensacionOn", p.kerfOn);
   o.set ("compensacionOff", p.kerfOff);
   o.set ("cambioChapa", p.sheetChange);
   o.set ("ficheroPorChapa", p.filePerSheet);
   o.set ("ejeZ", p.useZ);
   o.set ("zSeguridad", p.zSafe);
   o.set ("zProfundidad", p.zDepth);
   o.set ("zLengueta", p.zTab);
   o.set ("avanceBajada", p.plungeFeed);
   o.set ("rpm", p.spindleRpm);
   o.set ("pulgadas", p.inches);
   o.set ("incremental", p.incremental);
   o.set ("centroArcos", std::string (p.arcCentre == PostProcessor::ArcCentre::Absolute ? "absoluto" : p.arcCentre == PostProcessor::ArcCentre::Radius ? "radio" : "relativo"));
   o.set ("espacios", p.spaces);
   o.set ("modalG", p.modalCodes);
   o.set ("modalXY", p.modalCoordinates);
   o.set ("puntoDecimal", p.decimalPoint);
   o.set ("cifrasLinea", p.lineDigits);
   o.set ("vueltaLinea", p.lineWrap);
   o.set ("crlf", p.crlf);
   o.set ("unidadEssi", p.essiUnit);
   o.set ("apagarGrabado", p.markOff);
   o.set ("inicioChapa", linesToJs (p.sheetStart));
   o.set ("finChapa", linesToJs (p.sheetEnd));
   o.set ("inicioContorno", linesToJs (p.contourStart));
   o.set ("finContorno", linesToJs (p.contourEnd));
   o.set ("inicioAgujero", linesToJs (p.holeStart));
   o.set ("finAgujero", linesToJs (p.holeEnd));
   o.set ("agujeroPequeno", p.smallHole);
   o.set ("avanceAgujeroPequeno", p.smallHoleFeed);
   return o;
}

PostProcessor postFromJs (const val &o)
{
   PostProcessor p; // the generic one's values for anything missing
   p.id = text (o, "id", p.id);
   p.name = text (o, "nombre", p.name);
   p.description = text (o, "descripcion", p.description);
   p.extension = text (o, "extension", p.extension);
   const std::string dialect = text (o, "dialecto", "iso");
   p.dialect = dialect == "hpgl" ? PostProcessor::Dialect::Hpgl : dialect == "dxf" ? PostProcessor::Dialect::Dxf : dialect == "essi" ? PostProcessor::Dialect::Essi : PostProcessor::Dialect::Iso;
   p.lineNumbers = flag (o, "numerosDeLinea", p.lineNumbers);
   p.lineStart = static_cast<int> (number (o, "lineaInicio", p.lineStart));
   p.lineStep = static_cast<int> (number (o, "lineaPaso", p.lineStep));
   p.commentOpen = text (o, "comentarioAbre", p.commentOpen);
   p.commentClose = text (o, "comentarioCierra", p.commentClose);
   p.asciiComments = flag (o, "soloAscii", p.asciiComments);
   p.decimals = static_cast<int> (number (o, "decimales", p.decimals));
   p.trimZeros = flag (o, "quitarCeros", p.trimZeros);
   p.twoDigitCodes = flag (o, "dosCifras", p.twoDigitCodes);
   p.flipY = flag (o, "invertirY", p.flipY);
   p.programStart = linesFromJs (o["inicio"], p.programStart);
   p.setup = linesFromJs (o["preparacion"], p.setup);
   p.programEnd = linesFromJs (o["fin"], p.programEnd);
   p.programNumber = static_cast<int> (number (o, "numeroPrograma", p.programNumber));
   p.beamOn = text (o, "encender", p.beamOn);
   p.beamOff = text (o, "apagar", p.beamOff);
   p.powerScale = static_cast<int> (number (o, "potenciaMaxima", p.powerScale));
   p.markOn = text (o, "grabar", p.markOn);
   p.afterMarks = text (o, "trasGrabar", p.afterMarks);
   p.pierceDwell = flag (o, "pausaPerforar", p.pierceDwell);
   p.dwell = text (o, "pausa", p.dwell);
   p.arcs = flag (o, "arcos", p.arcs);
   p.arcTolerance = number (o, "toleranciaArcos", p.arcTolerance);
   p.machineKerf = flag (o, "compensacionMaquina", p.machineKerf);
   p.kerfOn = text (o, "compensacionOn", p.kerfOn);
   p.kerfOff = text (o, "compensacionOff", p.kerfOff);
   p.sheetChange = text (o, "cambioChapa", p.sheetChange);
   p.filePerSheet = flag (o, "ficheroPorChapa", p.filePerSheet);
   p.useZ = flag (o, "ejeZ", p.useZ);
   p.zSafe = number (o, "zSeguridad", p.zSafe);
   p.zDepth = number (o, "zProfundidad", p.zDepth);
   p.zTab = number (o, "zLengueta", p.zTab);
   p.plungeFeed = number (o, "avanceBajada", p.plungeFeed);
   p.spindleRpm = static_cast<int> (number (o, "rpm", p.spindleRpm));
   p.inches = flag (o, "pulgadas", p.inches);
   p.incremental = flag (o, "incremental", p.incremental);
   const std::string centre = text (o, "centroArcos", "relativo");
   p.arcCentre = centre == "absoluto" ? PostProcessor::ArcCentre::Absolute : centre == "radio" ? PostProcessor::ArcCentre::Radius : PostProcessor::ArcCentre::Relative;
   p.spaces = flag (o, "espacios", p.spaces);
   p.modalCodes = flag (o, "modalG", p.modalCodes);
   p.modalCoordinates = flag (o, "modalXY", p.modalCoordinates);
   p.decimalPoint = flag (o, "puntoDecimal", p.decimalPoint);
   p.lineDigits = static_cast<int> (number (o, "cifrasLinea", p.lineDigits));
   p.lineWrap = static_cast<int> (number (o, "vueltaLinea", p.lineWrap));
   p.crlf = flag (o, "crlf", p.crlf);
   p.essiUnit = number (o, "unidadEssi", p.essiUnit);
   p.markOff = text (o, "apagarGrabado", p.markOff);
   p.sheetStart = linesFromJs (o["inicioChapa"], p.sheetStart);
   p.sheetEnd = linesFromJs (o["finChapa"], p.sheetEnd);
   p.contourStart = linesFromJs (o["inicioContorno"], p.contourStart);
   p.contourEnd = linesFromJs (o["finContorno"], p.contourEnd);
   p.holeStart = linesFromJs (o["inicioAgujero"], p.holeStart);
   p.holeEnd = linesFromJs (o["finAgujero"], p.holeEnd);
   p.smallHole = number (o, "agujeroPequeno", p.smallHole);
   p.smallHoleFeed = static_cast<int> (number (o, "avanceAgujeroPequeno", p.smallHoleFeed));
   p.decimals = std::clamp (p.decimals, 0, 6);
   p.powerScale = std::max (1, p.powerScale);
   p.lineDigits = std::clamp (p.lineDigits, 0, 8);
   p.lineWrap = std::max (0, p.lineWrap);
   p.essiUnit = std::clamp (p.essiUnit, 0.0001, 10.0);
   p.smallHole = std::max (0.0, p.smallHole);
   p.smallHoleFeed = std::clamp (p.smallHoleFeed, 1, 200);
   return p;
}

val postDefinition (const std::string &id) { return postToJs (PostProcessor::byId (id)); }

val cut (const val &request)
{
   const std::vector<Part> parts = partsFromJs (request["parts"]);
   const val sheet = request["sheet"];
   const double width = number (sheet, "width", 3000.0);
   const double height = number (sheet, "height", 1500.0);
   const int sheets = static_cast<int> (number (request, "sheets", 1));
   std::vector<std::vector<int>> index, itemOf;
   const std::vector<std::vector<Polygon>> shapes = placedBySheet (parts, request["items"], sheets, &index, &itemOf);
   CutParams params = paramsFromJs (request["params"]);
   const int itemCount = request["items"]["length"].as<int> ();
   std::vector<double> itemSeconds (static_cast<size_t> (std::max (0, itemCount)), 0.0);
   params.leadIn = std::max (0.0, std::min (params.leadIn, number (request, "spacing", params.leadIn)));
   const CutPoint home {0.0, height};
   const Extras extras (request);
   std::vector<CutSheetPlan> plans;
   val out = val::object ();
   val list = val::array ();
   double seconds = 0.0;
   for (size_t sheet = 0; sheet < shapes.size (); ++sheet) {
      plans.push_back (extras.plan (shapes[sheet], sheet, params, home));
      const CutSheetPlan &p = plans.back ();
      seconds += p.seconds;
      if (p.pierces > 0) {
         seconds += params.sheetChange;
      }
      // Each part's share of the machine time (for the quote): what is done on its contours.
      for (const CutStep &step : p.steps) {
         if (step.contour < 0) {
            continue;
         }
         const int k = p.contours[static_cast<size_t> (step.contour)].item;
         if (k >= 0 && static_cast<size_t> (k) < itemOf[sheet].size ()) {
            itemSeconds[static_cast<size_t> (itemOf[sheet][static_cast<size_t> (k)])] += step.t1 - step.t0;
         }
      }
      val o = val::object ();
      o.set ("seconds", p.seconds);
      o.set ("cutLength", p.cutLength);
      o.set ("rapidLength", p.rapidLength);
      o.set ("pierces", p.pierces);
      o.set ("contours", static_cast<int> (p.contours.size ()));
      o.set ("markLength", p.markLength);
      o.set ("markedHoles", p.markedHoles);
      o.set ("sharedLength", p.sharedLength);
      o.set ("shieldHeld", p.shieldHeld);
      o.set ("shieldDetours", p.shieldDetours);
      list.call<void> ("push", o);
   }
   out.set ("sheets", list);
   out.set ("seconds", seconds);
   {
      val a = val::global ("Float64Array").new_ (itemSeconds.size ());
      a.call<void> ("set", val (emscripten::typed_memory_view (itemSeconds.size (), itemSeconds.data ())));
      out.set ("itemSeconds", a);
   }
   out.set ("cost", seconds / 3600.0 * params.costPerHour);
   const val chosen = request["post"];
   if (chosen.isString () ? !chosen.as<std::string> ().empty () : (!chosen.isUndefined () && !chosen.isNull ())) {
      setComments (request);
      const PostProcessor post = chosen.isString () ? PostProcessor::byId (chosen.as<std::string> ()) : postFromJs (chosen);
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
         for (size_t s = 0; s < shapes.size (); ++s) {
            program.push_back (extras.plan (shapes[s], s, exact, home));
         }
      }
      const std::string title = text (request, "title", "Nestalis");
      val files = val::array ();
      if (post.filePerSheet && program.size () > 1) {
         // One program per sheet, for the controls that want them so.
         for (size_t s = 0; s < program.size (); ++s) {
            PostProcessor::JobInfo one = info;
            one.firstSheet = static_cast<int> (s) + 1;
            const std::vector<std::vector<std::string>> its {names[s]};
            files.call<void> ("push", val::u8string (post.write ({program[s]}, params, height, title, &its, &one).c_str ()));
         }
      } else {
         files.call<void> ("push", val::u8string (post.write (program, params, height, title, &names, &info).c_str ()));
      }
      out.set ("programs", files);
      out.set ("program", files[0]);
      out.set ("extension", post.extension);
      // Written, read back and compared with the plan: that it cuts what is on the sheet.
      const PostProcessor::Check check = post.check (program, params, height);
      val c = val::object ();
      c.set ("ok", check.ok);
      val problems = val::array ();
      for (const std::string &t : check.problems) {
         problems.call<void> ("push", t);
      }
      c.set ("problems", problems);
      c.set ("contours", check.contours);
      c.set ("lines", check.lines);
      out.set ("check", c);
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

val sheetPlan (const val &request)
{
   // The cutting of one sheet, step by step, for the simulation.
   const std::vector<Part> parts = partsFromJs (request["parts"]);
   const double height = number (request["sheet"], "height", 1500.0);
   const int sheet = static_cast<int> (number (request, "index", 0));
   std::vector<std::vector<int>> itemOf;
   const std::vector<std::vector<Polygon>> shapes = placedBySheet (parts, request["items"], sheet + 1, nullptr, &itemOf);
   CutParams params = paramsFromJs (request["params"]);
   params.leadIn = std::max (0.0, std::min (params.leadIn, number (request, "spacing", params.leadIn)));
   const Extras extras (request);
   const CutSheetPlan plan = extras.plan (shapes.empty () ? std::vector<Polygon> {} : shapes.back (), static_cast<size_t> (sheet), params, {0.0, height});
   const std::vector<int> &items = itemOf.empty () ? std::vector<int> {} : itemOf.back ();
   val contours = val::array ();
   for (const CutContour &c : plan.contours) {
      std::vector<double> flat;
      flat.reserve (c.path.size () * 2);
      for (const CutPoint &p : c.path) {
         flat.push_back (p.x);
         flat.push_back (p.y);
      }
      val o = val::object ();
      val path = val::global ("Float64Array").new_ (flat.size ());
      path.call<void> ("set", val (emscripten::typed_memory_view (flat.size (), flat.data ())));
      o.set ("path", path);
      std::vector<unsigned char> on (c.cutting.begin (), c.cutting.end ());
      val cutting = val::global ("Uint8Array").new_ (on.size ());
      cutting.call<void> ("set", val (emscripten::typed_memory_view (on.size (), on.data ())));
      o.set ("cutting", cutting);
      o.set ("item", c.item >= 0 && static_cast<size_t> (c.item) < items.size () ? items[static_cast<size_t> (c.item)] : -1);
      o.set ("hole", c.hole);
      o.set ("length", c.length);
      contours.call<void> ("push", o);
   }
   std::vector<double> steps;
   steps.reserve (plan.steps.size () * 8);
   for (const CutStep &st : plan.steps) {
      steps.insert (steps.end (), {static_cast<double> (st.kind), st.from.x, st.from.y, st.to.x, st.to.y, st.t0, st.t1, static_cast<double> (st.contour)});
   }
   val out = val::object ();
   out.set ("contours", contours);
   val a = val::global ("Float64Array").new_ (steps.size ());
   a.call<void> ("set", val (emscripten::typed_memory_view (steps.size (), steps.data ())));
   out.set ("steps", a);
   val marks = val::array ();
   for (const auto &stroke : plan.marks) {
      std::vector<double> flat;
      for (const CutPoint &p : stroke) {
         flat.push_back (p.x);
         flat.push_back (p.y);
      }
      val m = val::global ("Float64Array").new_ (flat.size ());
      m.call<void> ("set", val (emscripten::typed_memory_view (flat.size (), flat.data ())));
      marks.call<void> ("push", m);
   }
   out.set ("marks", marks);
   out.set ("seconds", plan.seconds);
   out.set ("index", sheet);
   return out;
}

// --------------------------------------------------------------- tables, checks, contours

val settingToJs (const CutSetting &r)
{
   val o = val::object ();
   o.set ("material", familyKey (r.material));
   o.set ("thickness", r.thickness);
   o.set ("feed", r.feed);
   o.set ("pierceSeconds", r.pierceSeconds);
   o.set ("kerf", r.kerf);
   o.set ("leadIn", r.leadIn);
   o.set ("power", r.power);
   o.set ("gas", r.gas);
   o.set ("pressure", r.pressure);
   o.set ("drillBelow", r.drillBelow);
   o.set ("note", r.note);
   return o;
}

CutSetting settingFromJs (const val &o)
{
   CutSetting r;
   r.material = familyFromKey (text (o, "material", "steel"));
   r.thickness = number (o, "thickness", r.thickness);
   r.feed = number (o, "feed", r.feed);
   r.pierceSeconds = number (o, "pierceSeconds", r.pierceSeconds);
   r.kerf = number (o, "kerf", r.kerf);
   r.leadIn = number (o, "leadIn", r.leadIn);
   r.power = static_cast<int> (number (o, "power", r.power));
   r.gas = text (o, "gas");
   r.pressure = number (o, "pressure", r.pressure);
   r.drillBelow = number (o, "drillBelow", r.drillBelow);
   r.note = text (o, "note");
   return r;
}

val tableToJs (const CutTable &t)
{
   val o = val::object ();
   o.set ("id", t.id);
   o.set ("name", t.name);
   o.set ("process", t.process);
   val rows = val::array ();
   for (const CutSetting &r : t.rows) {
      rows.call<void> ("push", settingToJs (r));
   }
   o.set ("rows", rows);
   return o;
}

CutTable tableFromJs (const val &o)
{
   CutTable t;
   t.id = text (o, "id");
   t.name = text (o, "name");
   t.process = text (o, "process", t.process);
   if (o["rows"].isArray ()) {
      const int n = o["rows"]["length"].as<int> ();
      for (int i = 0; i < n; ++i) {
         t.rows.push_back (settingFromJs (o["rows"][i]));
      }
   }
   return t;
}

val cutTables ()
{
   val out = val::array ();
   for (const CutTable &t : CutTable::builtIns ()) {
      out.call<void> ("push", tableToJs (t));
   }
   return out;
}

val cutSetting (const val &request)
{
   const CutTable table = tableFromJs (request["table"]);
   const CutTable::Match m = table.find (text (request, "material"), number (request, "thickness", 1.0));
   val out = val::object ();
   out.set ("kind", std::string (m.kind == CutTable::Match::Exact     ? "exact"
                                 : m.kind == CutTable::Match::Between ? "between"
                                 : m.kind == CutTable::Match::Thinner ? "thinner"
                                                                      : "none"));
   out.set ("setting", settingToJs (m.setting));
   out.set ("below", m.below);
   out.set ("above", m.above);
   return out;
}

val tableFromCsv (const std::string &csv)
{
   CutTable t;
   std::string error;
   val out = val::object ();
   const bool ok = CutTable::fromCsv (csv, t, &error);
   out.set ("ok", ok);
   out.set ("error", error);
   out.set ("table", tableToJs (t));
   return out;
}

std::string tableToCsv (const val &table) { return tableFromJs (table).toCsv (); }

val checkParts (const val &request)
{
   const std::vector<Part> parts = partsFromJs (request["parts"]);
   PartCheckParams p;
   p.thickness = number (request, "thickness", 2.0);
   p.kerf = number (request, "kerf", 0.0);
   const double margin = number (request, "margin", 0.0);
   p.sheetWidth = number (request["sheet"], "width", 0.0) - 2.0 * margin;
   p.sheetHeight = number (request["sheet"], "height", 0.0) - 2.0 * margin;
   const std::vector<double> turns = request["rotations"].isArray () ? emscripten::convertJSArrayToNumberVector<double> (request["rotations"]) : std::vector<double> {0.0, 90.0};
   static const char *const kinds[] = {"tooBig", "belowKerf", "smallHoles", "narrowSlots", "narrowNotches", "thinWebs", "smallPart",
                                       "holeNearBend", "shortFlange", "bendThroughHole", "bendsCross", "bendTooLong", "bendTooHeavy"};
   val out = val::array ();
   for (const Part &part : parts) {
      p.rotations = part.rotations.empty () ? turns : part.rotations;
      val list = val::array ();
      for (const PartIssue &i : checkPart (part, p)) {
         val o = val::object ();
         o.set ("kind", std::string (kinds[static_cast<int> (i.kind)]));
         o.set ("severity", static_cast<int> (i.severity));
         o.set ("count", i.count);
         o.set ("size", i.size);
         val areas = val::array ();
         for (const Ring &r : i.areas) {
            areas.call<void> ("push", ringToJs (r));
         }
         o.set ("areas", areas);
         list.call<void> ("push", o);
      }
      out.call<void> ("push", list);
   }
   return out;
}

val partsOut (const std::vector<Part> &parts)
{
   val out = val::array ();
   for (const Part &p : parts) {
      out.call<void> ("push", partToJs (p));
   }
   return out;
}

val regions (const val &request)
{
   std::vector<Ring> rings;
   const val in = request["rings"];
   const int n = in["length"].as<int> ();
   for (int i = 0; i < n; ++i) {
      rings.push_back (ringFromJs (in[i]));
   }
   OutlineOptions o;
   o.nonZero = flag (request, "nonZero", true);
   o.simplify = number (request, "simplify", 0.01) * kScale;
   o.minArea = number (request, "minArea", 0.0) * kScale * kScale;
   const std::vector<Polygon> found = Outline::regions (rings, o);
   val out = val::array ();
   for (const Polygon &g : found) {
      Part p;
      p.shape = g;
      out.call<void> ("push", partToJs (p));
   }
   return out;
}

/// A picture (1: material, per pixel) as parts: as the desktop's ImagePartsDialog.
val traceImage (const val &request)
{
   const std::vector<unsigned char> mask = emscripten::convertJSArrayToNumberVector<unsigned char> (request["mask"]);
   const int w = static_cast<int> (number (request, "width", 0)), h = static_cast<int> (number (request, "height", 0));
   const double perPixel = number (request, "mmPerPixel", 1.0) * kScale;
   const double smooth = number (request, "smooth", 10.0);
   const std::string base = text (request, "name", "image");
   if (w <= 0 || h <= 0 || mask.size () < static_cast<size_t> (w) * static_cast<size_t> (h)) {
      return val::array ();
   }
   std::vector<Ring> rings;
   std::map<std::pair<int, int>, int> open;
   auto close = [&] (int x0, int x1, int top, int bottom) {
      const i64 X0 = std::llround (x0 * perPixel), X1 = std::llround (x1 * perPixel);
      const i64 Y0 = std::llround (top * perPixel), Y1 = std::llround (bottom * perPixel);
      rings.push_back (Ring {{X0, Y0}, {X1, Y0}, {X1, Y1}, {X0, Y1}});
   };
   for (int y = 0; y <= h; ++y) {
      std::map<std::pair<int, int>, int> next;
      if (y < h) {
         const unsigned char *row = mask.data () + static_cast<size_t> (y) * static_cast<size_t> (w);
         for (int x = 0; x < w;) {
            if (!row[x]) {
               ++x;
               continue;
            }
            const int x0 = x;
            while (x < w && row[x]) {
               ++x;
            }
            const auto key = std::make_pair (x0, x);
            const auto found = open.find (key);
            next[key] = found != open.end () ? found->second : y;
         }
      }
      for (const auto &run : open) {
         const auto it = next.find (run.first);
         if (it == next.end () || it->second != run.second) {
            close (run.first.first, run.first.second, run.second, y);
         }
      }
      open = std::move (next);
   }
   OutlineOptions o;
   o.smooth = smooth > 0 ? 2 : 0;
   o.smoothReach = perPixel;
   o.simplify = smooth / 20.0 * perPixel;
   o.minArea = 0.0005 * w * h * perPixel * perPixel;
   std::vector<Polygon> found = Outline::regions (rings, o);
   std::sort (found.begin (), found.end (), [] (const Polygon &a, const Polygon &b) {
      const Box ba = Geometry::boundingBox (a.outer), bb = Geometry::boundingBox (b.outer);
      return ba.min_y != bb.min_y ? ba.min_y < bb.min_y : ba.min_x < bb.min_x;
   });
   val out = val::object ();
   val placed = val::array (); // where they are on the picture, for the preview
   std::vector<std::string> names;
   for (size_t i = 0; i < found.size (); ++i) {
      names.push_back (found.size () == 1 ? base : base + " " + std::to_string (i + 1));
      Part p;
      p.shape = found[i];
      placed.call<void> ("push", partToJs (p));
   }
   out.set ("placed", placed);
   out.set ("parts", partsOut (Outline::toParts (found, names, base)));
   return out;
}

// ----------------------------------------------------------------------------- by hand

ManualLayout layout;

val layoutState ()
{
   val out = val::object ();
   val items = val::array ();
   for (const SolutionItem &it : layout.items ()) {
      val i = val::object ();
      i.set ("part", it.partIndex);
      i.set ("sheet", it.binIndex);
      i.set ("x", static_cast<double> (it.tx) / kScale);
      i.set ("y", static_cast<double> (it.ty) / kScale);
      i.set ("rot", it.rotationDeg);
      items.call<void> ("push", i);
   }
   out.set ("items", items);
   out.set ("sheets", layout.sheetCount ());
   std::vector<char> bad = layout.conflicts ();
   std::vector<unsigned char> b (bad.begin (), bad.end ());
   val conflicts = val::global ("Uint8Array").new_ (b.size ());
   conflicts.call<void> ("set", val (emscripten::typed_memory_view (b.size (), b.data ())));
   out.set ("conflicts", conflicts);
   const Solution s = layout.solution ();
   out.set ("density", s.density);
   out.set ("utilization", s.utilization);
   out.set ("usedWidth", s.usedWidth);
   return out;
}

void trimSheets ()
{
   while (layout.removeLastSheet ()) {
   }
}

val layoutReset (const val &request)
{
   Bin bin = binFromJs (request["sheet"]);
   Solution start;
   const val items = request["items"];
   const int n = items.isArray () ? items["length"].as<int> () : 0;
   for (int i = 0; i < n; ++i) {
      const val it = items[i];
      SolutionItem item;
      item.partIndex = static_cast<int> (number (it, "part", -1));
      item.binIndex = static_cast<int> (number (it, "sheet", 0));
      item.tx = toInternal (number (it, "x", 0.0));
      item.ty = toInternal (number (it, "y", 0.0));
      item.rotationDeg = number (it, "rot", 0.0);
      start.placements.push_back (item);
   }
   start.binsUsed = std::max (1, static_cast<int> (number (request, "sheets", 1)));
   layout.reset (partsFromJs (request["parts"]), std::move (bin), toInternal (number (request, "spacing", 5.0)),
                 toInternal (number (request, "margin", 10.0)), &start);
   return layoutState ();
}

/// Moves (or turns, or takes to another sheet) item `index` to the free place nearest to (x, y).
val layoutMove (int index, double x, double y, double rot, int sheet)
{
   val out = val::object ();
   const auto &items = layout.items ();
   bool ok = false;
   if (index >= 0 && index < static_cast<int> (items.size ())) {
      const int part = items[static_cast<size_t> (index)].partIndex;
      while (sheet >= layout.sheetCount ()) {
         layout.addSheet ();
      }
      if (ManualLayout::turnAllowed (layout.parts ()[static_cast<size_t> (part)], rot)) {
         if (const auto p = layout.resolve (part, rot, sheet, {toInternal (x), toInternal (y)}, index)) {
            layout.setItem (index, rot, sheet, *p);
            ok = true;
         }
      }
   }
   trimSheets ();
   out = layoutState ();
   out.set ("ok", ok);
   return out;
}

/// One more copy of `part`, at the first free place (a new sheet if there is none).
val layoutAdd (int part, double rot)
{
   bool ok = false;
   if (part >= 0 && part < static_cast<int> (layout.parts ().size ())) {
      auto where = layout.autoPlace (part, rot);
      if (!where) {
         layout.addSheet ();
         where = layout.autoPlace (part, rot);
      }
      if (where) {
         layout.addItem (part, rot, where->first, where->second);
         ok = true;
      }
   }
   trimSheets ();
   val out = layoutState ();
   out.set ("ok", ok);
   return out;
}

val layoutRemove (int index)
{
   if (index >= 0 && index < static_cast<int> (layout.items ().size ())) {
      layout.removeItem (index);
   }
   trimSheets ();
   return layoutState ();
}

/// Fills the room left on `sheet` with copies of `part` (at most `limit`).
val layoutFill (int part, int sheet, const val &rotations, int limit)
{
   std::vector<double> angles = rotations.isArray () ? emscripten::convertJSArrayToNumberVector<double> (rotations) : std::vector<double> {0.0};
   const int added = layout.fill (part, sheet, angles, std::max (0, limit));
   val out = layoutState ();
   out.set ("added", added);
   return out;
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
   emscripten::function ("sheetPlan", &sheetPlan);
   emscripten::function ("postDefinition", &postDefinition);
   emscripten::function ("cutTables", &cutTables);
   emscripten::function ("cutSetting", &cutSetting);
   emscripten::function ("tableFromCsv", &tableFromCsv);
   emscripten::function ("tableToCsv", &tableToCsv);
   emscripten::function ("checkParts", &checkParts);
   emscripten::function ("regions", &regions);
   emscripten::function ("traceImage", &traceImage);
   emscripten::function ("layoutReset", &layoutReset);
   emscripten::function ("layoutState", &layoutState);
   emscripten::function ("layoutMove", &layoutMove);
   emscripten::function ("layoutAdd", &layoutAdd);
   emscripten::function ("layoutRemove", &layoutRemove);
   emscripten::function ("layoutFill", &layoutFill);
}
