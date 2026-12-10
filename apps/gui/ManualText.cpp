#include "ManualText.hpp"
#include "I18n.hpp"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#if QT_CONFIG(process)
#include <QProcess>
#endif
#include <QStandardPaths>
#include <QTextDocument>

#if (defined(_WIN32) || defined(__EMSCRIPTEN__)) && __has_include(<QtZlib/zlib.h>)
#include <QtZlib/zlib.h> // the zlib inside Qt (static Qt on Windows and in the web browser)
#else
#include <zlib.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

// ============================================================================ PDF values

struct Value;
using Dict = std::map<QByteArray, Value>;

struct Value {
   enum Kind { Null, Bool, Number, String, Name, Array, Dictionary, Ref, Operator } kind {Null};
   double number {0.0};
   QByteArray bytes; ///< string (decoded), name (without /), operator
   std::vector<Value> items;
   std::shared_ptr<Dict> dict;
   int ref {0};

   bool is (Kind k) const { return kind == k; }
   const Value &operator[] (const char *key) const
   {
      static const Value none;
      if (kind != Dictionary || !dict) {
         return none;
      }
      const auto it = dict->find (QByteArray (key));
      return it == dict->end () ? none : it->second;
   }
};

bool isWhite (char c)
{
   return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0';
}

bool isDelimiter (char c)
{
   return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%';
}

/// Reads PDF values (and, in content streams, operators) from bytes.
class Lexer
{
public:
   Lexer (const QByteArray &d, int at = 0) : d_ (d), i_ (at) {}
   int pos () const { return i_; }
   void seek (int at) { i_ = at; }
   bool atEnd ()
   {
      skip ();
      return i_ >= d_.size ();
   }

   void skip ()
   {
      while (i_ < d_.size ()) {
         if (isWhite (d_[i_])) {
            ++i_;
         } else if (d_[i_] == '%') {
            while (i_ < d_.size () && d_[i_] != '\n' && d_[i_] != '\r') {
               ++i_;
            }
         } else {
            break;
         }
      }
   }

   Value next (int depth = 0)
   {
      Value v;
      skip ();
      if (i_ >= d_.size () || depth > 64) {
         return v;
      }
      const char c = d_[i_];
      if (c == '/') {
         ++i_;
         v.kind = Value::Name;
         while (i_ < d_.size () && !isWhite (d_[i_]) && !isDelimiter (d_[i_])) {
            if (d_[i_] == '#' && i_ + 2 < d_.size ()) {
               bool ok = false;
               const int x = d_.mid (i_ + 1, 2).toInt (&ok, 16);
               if (ok) {
                  v.bytes += static_cast<char> (x);
                  i_ += 3;
                  continue;
               }
            }
            v.bytes += d_[i_++];
         }
         return v;
      }
      if (c == '(') {
         v.kind = Value::String;
         v.bytes = literal ();
         return v;
      }
      if (c == '<' && i_ + 1 < d_.size () && d_[i_ + 1] == '<') {
         i_ += 2;
         v.kind = Value::Dictionary;
         v.dict = std::make_shared<Dict> ();
         while (true) {
            skip ();
            if (i_ >= d_.size ()) {
               break;
            }
            if (d_[i_] == '>' && i_ + 1 < d_.size () && d_[i_ + 1] == '>') {
               i_ += 2;
               break;
            }
            const Value key = next (depth + 1);
            if (!key.is (Value::Name)) {
               if (key.is (Value::Null) && i_ < d_.size ()) {
                  ++i_; // not a value: step over it
               }
               continue;
            }
            (*v.dict)[key.bytes] = next (depth + 1);
         }
         return v;
      }
      if (c == '<') {
         ++i_;
         v.kind = Value::String;
         QByteArray hex;
         while (i_ < d_.size () && d_[i_] != '>') {
            if (!isWhite (d_[i_])) {
               hex += d_[i_];
            }
            ++i_;
         }
         ++i_;
         if (hex.size () % 2) {
            hex += '0';
         }
         v.bytes = QByteArray::fromHex (hex);
         return v;
      }
      if (c == '[') {
         ++i_;
         v.kind = Value::Array;
         while (true) {
            skip ();
            if (i_ >= d_.size ()) {
               break;
            }
            if (d_[i_] == ']') {
               ++i_;
               break;
            }
            const int before = i_;
            v.items.push_back (next (depth + 1));
            if (i_ == before) {
               ++i_;
            }
         }
         return v;
      }
      if (c == ']' || c == '>' || c == ')' || c == '{' || c == '}') {
         ++i_;
         v.kind = Value::Operator;
         v.bytes = QByteArray (1, c);
         return v;
      }
      if (c == '+' || c == '-' || c == '.' || (c >= '0' && c <= '9')) {
         int j = i_ + 1;
         while (j < d_.size () && (std::isdigit (static_cast<unsigned char> (d_[j])) || d_[j] == '.')) {
            ++j;
         }
         v.kind = Value::Number;
         v.number = d_.mid (i_, j - i_).toDouble ();
         i_ = j;
         // "12 0 R": a reference.
         const int save = i_;
         if (v.number >= 0 && v.number == std::floor (v.number)) {
            skip ();
            int k = i_;
            while (k < d_.size () && std::isdigit (static_cast<unsigned char> (d_[k]))) {
               ++k;
            }
            if (k > i_) {
               int m = k;
               while (m < d_.size () && isWhite (d_[m])) {
                  ++m;
               }
               if (m < d_.size () && d_[m] == 'R' && (m + 1 >= d_.size () || isWhite (d_[m + 1]) || isDelimiter (d_[m + 1]))) {
                  v.kind = Value::Ref;
                  v.ref = static_cast<int> (v.number);
                  i_ = m + 1;
                  return v;
               }
            }
         }
         i_ = save;
         return v;
      }
      // A keyword: true, false, null, or an operator of a content stream.
      int j = i_;
      while (j < d_.size () && !isWhite (d_[j]) && !isDelimiter (d_[j])) {
         ++j;
      }
      if (j == i_) {
         ++i_;
         return v;
      }
      const QByteArray word = d_.mid (i_, j - i_);
      i_ = j;
      if (word == "true" || word == "false") {
         v.kind = Value::Bool;
         v.number = word == "true";
      } else if (word == "null") {
         v.kind = Value::Null;
      } else {
         v.kind = Value::Operator;
         v.bytes = word;
      }
      return v;
   }

private:
   QByteArray literal ()
   {
      QByteArray out;
      ++i_; // (
      int depth = 1;
      while (i_ < d_.size ()) {
         const char c = d_[i_++];
         if (c == '\\' && i_ < d_.size ()) {
            const char e = d_[i_++];
            switch (e) {
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case '\r':
               if (i_ < d_.size () && d_[i_] == '\n') {
                  ++i_;
               }
               break;
            case '\n': break;
            default:
               if (e >= '0' && e <= '7') {
                  int n = e - '0';
                  for (int k = 0; k < 2 && i_ < d_.size () && d_[i_] >= '0' && d_[i_] <= '7'; ++k) {
                     n = n * 8 + (d_[i_++] - '0');
                  }
                  out += static_cast<char> (n & 0xFF);
               } else {
                  out += e;
               }
            }
            continue;
         }
         if (c == '(') {
            ++depth;
         } else if (c == ')' && --depth == 0) {
            break;
         }
         out += c;
      }
      return out;
   }

   const QByteArray &d_;
   int i_;
};

// ============================================================================ decoding

QByteArray inflate (const QByteArray &in)
{
   QByteArray out;
   if (in.isEmpty ()) {
      return out;
   }
   z_stream z {};
   if (inflateInit2 (&z, 15 + 32) != Z_OK) { // zlib or gzip header
      return out;
   }
   z.next_in = reinterpret_cast<Bytef *> (const_cast<char *> (in.constData ()));
   z.avail_in = static_cast<uInt> (in.size ());
   char buf[65536];
   int ret = Z_OK;
   while (ret == Z_OK && out.size () < 128 * 1024 * 1024) {
      z.next_out = reinterpret_cast<Bytef *> (buf);
      z.avail_out = sizeof buf;
      ret = inflate (&z, Z_SYNC_FLUSH);
      out.append (buf, static_cast<int> (sizeof buf - z.avail_out));
      if (ret == Z_BUF_ERROR && z.avail_in == 0) {
         break; // truncated: what came out is kept
      }
   }
   inflateEnd (&z);
   if (out.isEmpty ()) {
      // Some writers leave out the zlib header: raw deflate.
      z_stream r {};
      if (inflateInit2 (&r, -15) == Z_OK) {
         r.next_in = reinterpret_cast<Bytef *> (const_cast<char *> (in.constData ()));
         r.avail_in = static_cast<uInt> (in.size ());
         int rr = Z_OK;
         while (rr == Z_OK && out.size () < 128 * 1024 * 1024) {
            r.next_out = reinterpret_cast<Bytef *> (buf);
            r.avail_out = sizeof buf;
            rr = inflate (&r, Z_SYNC_FLUSH);
            out.append (buf, static_cast<int> (sizeof buf - r.avail_out));
            if (rr == Z_BUF_ERROR && r.avail_in == 0) {
               break;
            }
         }
         inflateEnd (&r);
      }
   }
   return out;
}

QByteArray ascii85 (const QByteArray &in)
{
   QByteArray out;
   quint32 tuple = 0;
   int count = 0;
   for (int i = 0; i < in.size (); ++i) {
      const char c = in[i];
      if (c == '~') {
         break;
      }
      if (isWhite (c)) {
         continue;
      }
      if (c == 'z' && count == 0) {
         out.append (4, '\0');
         continue;
      }
      if (c < '!' || c > 'u') {
         continue;
      }
      tuple = tuple * 85 + static_cast<quint32> (c - '!');
      if (++count == 5) {
         for (int k = 3; k >= 0; --k) {
            out += static_cast<char> ((tuple >> (8 * k)) & 0xFF);
         }
         tuple = 0;
         count = 0;
      }
   }
   if (count > 1) {
      for (int k = count; k < 5; ++k) {
         tuple = tuple * 85 + 84;
      }
      for (int k = 3; k > 3 - (count - 1); --k) {
         out += static_cast<char> ((tuple >> (8 * k)) & 0xFF);
      }
   }
   return out;
}

/// PNG predictors (xref and object streams sometimes use them).
QByteArray unpredict (const QByteArray &in, int predictor, int columns, int colors, int bits)
{
   if (predictor < 10) {
      return in;
   }
   const int bpp = std::max (1, colors * bits / 8);
   const int row = (columns * colors * bits + 7) / 8;
   QByteArray out;
   QByteArray prev (row, '\0');
   for (int at = 0; at + row + 1 <= in.size (); at += row + 1) {
      const int type = static_cast<unsigned char> (in[at]);
      QByteArray cur = in.mid (at + 1, row);
      for (int i = 0; i < row; ++i) {
         const int a = i >= bpp ? static_cast<unsigned char> (cur[i - bpp]) : 0;
         const int b = static_cast<unsigned char> (prev[i]);
         const int c = i >= bpp ? static_cast<unsigned char> (prev[i - bpp]) : 0;
         int x = static_cast<unsigned char> (cur[i]);
         switch (type) {
         case 1: x += a; break;
         case 2: x += b; break;
         case 3: x += (a + b) / 2; break;
         case 4: {
            const int p = a + b - c, pa = std::abs (p - a), pb = std::abs (p - b), pc = std::abs (p - c);
            x += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            break;
         }
         default: break;
         }
         cur[i] = static_cast<char> (x & 0xFF);
      }
      out += cur;
      prev = cur;
   }
   return out;
}

// ============================================================================ protected PDFs
//
// Most protected manuals open without a password: they only forbid printing or copying, and their
// streams are encrypted with a key that the file itself gives (the standard security handler with
// an empty user password). Revisions 2 to 6: RC4 40–128 bits, AES-128 and AES-256.

namespace crypt
{
/// AES (FIPS 197), for decrypting streams and for the key of revision 6.
class Aes
{
public:
   explicit Aes (const unsigned char *key, int bytes)
   {
      tables ();
      const int nk = bytes / 4;
      rounds_ = nk + 6;
      const int words = 4 * (rounds_ + 1);
      std::memcpy (rk_, key, static_cast<size_t> (bytes));
      unsigned char rcon = 1;
      for (int i = nk; i < words; ++i) {
         unsigned char t[4];
         std::memcpy (t, rk_ + 4 * (i - 1), 4);
         if (i % nk == 0) {
            const unsigned char first = t[0];
            t[0] = static_cast<unsigned char> (sbox ()[t[1]] ^ rcon);
            t[1] = sbox ()[t[2]];
            t[2] = sbox ()[t[3]];
            t[3] = sbox ()[first];
            rcon = mul2 (rcon);
         } else if (nk > 6 && i % nk == 4) {
            for (unsigned char &b : t) {
               b = sbox ()[b];
            }
         }
         for (int j = 0; j < 4; ++j) {
            rk_[4 * i + j] = static_cast<unsigned char> (rk_[4 * (i - nk) + j] ^ t[j]);
         }
      }
   }

   void encrypt (unsigned char *s) const
   {
      add (s, 0);
      for (int r = 1; r <= rounds_; ++r) {
         for (int i = 0; i < 16; ++i) {
            s[i] = sbox ()[s[i]];
         }
         shift (s, false);
         if (r < rounds_) {
            for (int c = 0; c < 4; ++c) {
               unsigned char *a = s + 4 * c;
               const unsigned char a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3], x = static_cast<unsigned char> (a0 ^ a1 ^ a2 ^ a3);
               a[0] = static_cast<unsigned char> (a0 ^ x ^ mul2 (static_cast<unsigned char> (a0 ^ a1)));
               a[1] = static_cast<unsigned char> (a1 ^ x ^ mul2 (static_cast<unsigned char> (a1 ^ a2)));
               a[2] = static_cast<unsigned char> (a2 ^ x ^ mul2 (static_cast<unsigned char> (a2 ^ a3)));
               a[3] = static_cast<unsigned char> (a3 ^ x ^ mul2 (static_cast<unsigned char> (a3 ^ a0)));
            }
         }
         add (s, r);
      }
   }

   void decrypt (unsigned char *s) const
   {
      add (s, rounds_);
      for (int r = rounds_ - 1; r >= 0; --r) {
         shift (s, true);
         for (int i = 0; i < 16; ++i) {
            s[i] = inverse ()[s[i]];
         }
         add (s, r);
         if (r > 0) {
            for (int c = 0; c < 4; ++c) {
               unsigned char *a = s + 4 * c;
               const unsigned char a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
               a[0] = static_cast<unsigned char> (mul (a0, 14) ^ mul (a1, 11) ^ mul (a2, 13) ^ mul (a3, 9));
               a[1] = static_cast<unsigned char> (mul (a0, 9) ^ mul (a1, 14) ^ mul (a2, 11) ^ mul (a3, 13));
               a[2] = static_cast<unsigned char> (mul (a0, 13) ^ mul (a1, 9) ^ mul (a2, 14) ^ mul (a3, 11));
               a[3] = static_cast<unsigned char> (mul (a0, 11) ^ mul (a1, 13) ^ mul (a2, 9) ^ mul (a3, 14));
            }
         }
      }
   }

   /// CBC: the first 16 bytes are the vector; the padding is taken off.
   static QByteArray decryptCbc (const QByteArray &key, const QByteArray &data, bool padded = true, const QByteArray &iv = QByteArray ())
   {
      const QByteArray vector = iv.isEmpty () ? data.left (16) : iv;
      const QByteArray body = iv.isEmpty () ? data.mid (16) : data;
      if (vector.size () != 16 || body.size () % 16 != 0 || body.isEmpty ()) {
         return QByteArray ();
      }
      const Aes aes (reinterpret_cast<const unsigned char *> (key.constData ()), key.size ());
      QByteArray out (body.size (), '\0');
      unsigned char prev[16];
      std::memcpy (prev, vector.constData (), 16);
      for (int at = 0; at < body.size (); at += 16) {
         unsigned char block[16];
         std::memcpy (block, body.constData () + at, 16);
         aes.decrypt (block);
         for (int i = 0; i < 16; ++i) {
            out[at + i] = static_cast<char> (block[i] ^ prev[i]);
         }
         std::memcpy (prev, body.constData () + at, 16);
      }
      if (padded) {
         const int pad = static_cast<unsigned char> (out.back ());
         if (pad >= 1 && pad <= 16) {
            out.chop (pad);
         }
      }
      return out;
   }

   static QByteArray encryptCbc (const QByteArray &key, const QByteArray &iv, const QByteArray &data)
   {
      const Aes aes (reinterpret_cast<const unsigned char *> (key.constData ()), key.size ());
      QByteArray out (data.size (), '\0');
      unsigned char prev[16];
      std::memcpy (prev, iv.constData (), 16);
      for (int at = 0; at + 16 <= data.size (); at += 16) {
         unsigned char block[16];
         for (int i = 0; i < 16; ++i) {
            block[i] = static_cast<unsigned char> (data[at + i] ^ prev[i]);
         }
         aes.encrypt (block);
         std::memcpy (out.data () + at, block, 16);
         std::memcpy (prev, block, 16);
      }
      return out;
   }

private:
   static unsigned char mul2 (unsigned char a) { return static_cast<unsigned char> ((a << 1) ^ ((a & 0x80) ? 0x1B : 0)); }
   static unsigned char mul (unsigned char a, unsigned char b)
   {
      unsigned char p = 0;
      for (int i = 0; i < 8; ++i) {
         if (b & 1) {
            p ^= a;
         }
         a = mul2 (a);
         b >>= 1;
      }
      return p;
   }
   static std::array<unsigned char, 256> &sbox ()
   {
      static std::array<unsigned char, 256> s {};
      return s;
   }
   static std::array<unsigned char, 256> &inverse ()
   {
      static std::array<unsigned char, 256> s {};
      return s;
   }
   /// The S-box, worked out (the inverse in GF(2⁸) and the affine map) rather than copied.
   static void tables ()
   {
      static const bool done = [] {
         for (int x = 0; x < 256; ++x) {
            unsigned char inv = 0;
            if (x) {
               for (int y = 1; y < 256; ++y) {
                  if (mul (static_cast<unsigned char> (x), static_cast<unsigned char> (y)) == 1) {
                     inv = static_cast<unsigned char> (y);
                     break;
                  }
               }
            }
            unsigned char s = inv;
            for (int k = 1; k <= 4; ++k) {
               s ^= static_cast<unsigned char> ((inv << k) | (inv >> (8 - k)));
            }
            s ^= 0x63;
            sbox ()[x] = s;
            inverse ()[s] = static_cast<unsigned char> (x);
         }
         return true;
      }();
      (void) done;
   }
   void add (unsigned char *s, int round) const
   {
      for (int i = 0; i < 16; ++i) {
         s[i] ^= rk_[16 * round + i];
      }
   }
   static void shift (unsigned char *s, bool back)
   {
      unsigned char t[16];
      for (int c = 0; c < 4; ++c) {
         for (int r = 0; r < 4; ++r) {
            const int from = back ? (c - r + 4) % 4 : (c + r) % 4;
            t[4 * c + r] = s[4 * from + r];
         }
      }
      std::memcpy (s, t, 16);
   }

   unsigned char rk_[240] {};
   int rounds_ {10};
};

QByteArray rc4 (const QByteArray &key, const QByteArray &data)
{
   unsigned char s[256];
   for (int i = 0; i < 256; ++i) {
      s[i] = static_cast<unsigned char> (i);
   }
   if (key.isEmpty ()) {
      return data;
   }
   for (int i = 0, j = 0; i < 256; ++i) {
      j = (j + s[i] + static_cast<unsigned char> (key[i % key.size ()])) & 0xFF;
      std::swap (s[i], s[j]);
   }
   QByteArray out (data.size (), '\0');
   for (int k = 0, i = 0, j = 0; k < data.size (); ++k) {
      i = (i + 1) & 0xFF;
      j = (j + s[i]) & 0xFF;
      std::swap (s[i], s[j]);
      out[k] = static_cast<char> (data[k] ^ s[(s[i] + s[j]) & 0xFF]);
   }
   return out;
}

QByteArray md5 (const QByteArray &d)
{
   return QCryptographicHash::hash (d, QCryptographicHash::Md5);
}

const QByteArray &padding ()
{
   static const QByteArray p = QByteArray::fromHex ("28BF4E5E4E758A4164004E56FFFA01082E2E00B6D0683E802F0CA9FE6453697A");
   return p;
}

/// Revision 6: the hash of a password (ISO 32000-2, algorithm 2.B).
QByteArray hash6 (const QByteArray &password, const QByteArray &salt, const QByteArray &user)
{
   QByteArray k = QCryptographicHash::hash (password + salt + user, QCryptographicHash::Sha256);
   for (int round = 0;; ++round) {
      const QByteArray k1 = (password + k + user).repeated (64);
      const QByteArray e = Aes::encryptCbc (k.left (16), k.mid (16, 16), k1);
      int sum = 0;
      for (int i = 0; i < 16; ++i) {
         sum += static_cast<unsigned char> (e[i]);
      }
      const QCryptographicHash::Algorithm next = sum % 3 == 0 ? QCryptographicHash::Sha256 : sum % 3 == 1 ? QCryptographicHash::Sha384 : QCryptographicHash::Sha512;
      k = QCryptographicHash::hash (e, next);
      if (round >= 63 && static_cast<unsigned char> (e.back ()) <= round - 31) {
         break;
      }
      if (round > 2000) {
         break;
      }
   }
   return k.left (32);
}
} // namespace crypt

// ============================================================================ the document

struct Object {
   Value value;
   QByteArray raw; ///< stream data, still encoded
   bool stream {false};
   int number {0}, generation {0}; ///< for the key of a protected PDF
   bool inObjectStream {false}; ///< decrypted with its object stream
};

class Pdf
{
public:
   explicit Pdf (const QByteArray &data) : data_ (data) { scan (); }

   bool encrypted () const { return encrypted_; }
   /// Protected with a key the file does not give (a password to open it, or another handler).
   bool locked () const { return encrypted_ && !key_.ready; }
   /// Protected with a password to open it (not only against copying).
   bool needsPassword () const { return key_.password; }

   const Value &resolve (const Value &v, int depth = 0) const
   {
      if (!v.is (Value::Ref) || depth > 32) {
         return v;
      }
      const auto it = objects_.find (v.ref);
      static const Value none;
      return it == objects_.end () ? none : resolve (it->second.value, depth + 1);
   }

   /// The decoded data of a stream (a reference or the object itself).
   QByteArray stream (const Value &ref) const
   {
      if (!ref.is (Value::Ref)) {
         return QByteArray ();
      }
      const auto it = objects_.find (ref.ref);
      if (it == objects_.end () || !it->second.stream) {
         return QByteArray ();
      }
      return decode (it->second);
   }

   /// The pages, in order, each with the resources it inherits.
   struct Page {
      Value dict;
      Value resources;
   };
   std::vector<Page> pages () const
   {
      std::vector<Page> out;
      std::set<int> seen;
      const Value &root = resolve (root_);
      collect (root["Pages"], Value (), out, seen, 0);
      if (out.empty ()) {
         // No usable page tree: every page object, in file order.
         std::vector<std::pair<int, int>> order;
         for (const auto &[id, o] : objects_) {
            const Value &t = o.value["Type"];
            if (t.is (Value::Name) && t.bytes == "Page") {
               order.emplace_back (o.offset, id);
            }
         }
         std::sort (order.begin (), order.end ());
         for (const auto &[offset, id] : order) {
            Value r;
            r.kind = Value::Ref;
            r.ref = id;
            out.push_back (Page {resolve (r), resolve (r)["Resources"]});
         }
      }
      return out;
   }

private:
   struct Stored : Object {
      int offset {0};
   };

   void collect (const Value &nodeRef, Value resources, std::vector<Page> &out, std::set<int> &seen, int depth) const
   {
      if (depth > 40 || out.size () > 20000) {
         return;
      }
      if (nodeRef.is (Value::Ref) && !seen.insert (nodeRef.ref).second) {
         return; // a loop in the tree
      }
      const Value &node = resolve (nodeRef);
      if (!node.is (Value::Dictionary)) {
         return;
      }
      if (node["Resources"].kind != Value::Null) {
         resources = node["Resources"];
      }
      const Value &kids = resolve (node["Kids"]);
      if (kids.is (Value::Array)) {
         for (const Value &k : kids.items) {
            collect (k, resources, out, seen, depth + 1);
         }
      } else {
         out.push_back (Page {node, resources});
      }
   }

   QByteArray decode (const Object &o) const
   {
      QByteArray d = o.raw;
      const Value &filter = resolve (o.value["Filter"]);
      const Value &parms = resolve (o.value["DecodeParms"]);
      std::vector<QByteArray> filters;
      std::vector<Value> params;
      if (filter.is (Value::Name)) {
         filters.push_back (filter.bytes);
         params.push_back (parms);
      } else if (filter.is (Value::Array)) {
         for (size_t i = 0; i < filter.items.size (); ++i) {
            filters.push_back (resolve (filter.items[i]).bytes);
            params.push_back (parms.is (Value::Array) && i < parms.items.size () ? resolve (parms.items[i]) : Value ());
         }
      }
      if (key_.ready && key_.method != Key::None && !o.inObjectStream && !(o.value["Type"].is (Value::Name) && o.value["Type"].bytes == "XRef")) {
         d = decrypt (o.number, o.generation, d);
      }
      for (size_t i = 0; i < filters.size (); ++i) {
         const QByteArray &f = filters[i];
         if (f == "Crypt") {
            continue; // done above
         }
         if (f == "FlateDecode" || f == "Fl") {
            d = inflate (d);
            const Value &p = params[i];
            if (p.is (Value::Dictionary) && p["Predictor"].number >= 10) {
               d = unpredict (d, static_cast<int> (p["Predictor"].number), std::max (1, static_cast<int> (p["Columns"].number)),
                              std::max (1, p["Colors"].kind == Value::Null ? 1 : static_cast<int> (p["Colors"].number)),
                              std::max (1, p["BitsPerComponent"].kind == Value::Null ? 8 : static_cast<int> (p["BitsPerComponent"].number)));
            }
         } else if (f == "ASCII85Decode" || f == "A85") {
            d = ascii85 (d);
         } else if (f == "ASCIIHexDecode" || f == "AHx") {
            QByteArray hex;
            for (char c : d) {
               if (c == '>') {
                  break;
               }
               if (!isWhite (c)) {
                  hex += c;
               }
            }
            d = QByteArray::fromHex (hex);
         } else {
            return QByteArray (); // images and the like: no text in them
         }
      }
      return d;
   }

   void scan ()
   {
      const QByteArray &d = data_;
      int at = 0;
      while (true) {
         const int obj = d.indexOf ("obj", at);
         if (obj < 0) {
            break;
         }
         at = obj + 3;
         if (at < d.size () && !isWhite (d[at]) && !isDelimiter (d[at])) {
            continue; // "objects", "endobj" is found by its own
         }
         // "<id> <gen> obj"
         int k = obj - 1;
         while (k >= 0 && isWhite (d[k])) {
            --k;
         }
         int gen = k;
         while (k >= 0 && std::isdigit (static_cast<unsigned char> (d[k]))) {
            --k;
         }
         if (k == gen) {
            continue;
         }
         const int generation = d.mid (k + 1, gen - k).toInt ();
         while (k >= 0 && isWhite (d[k])) {
            --k;
         }
         const int idEnd = k;
         while (k >= 0 && std::isdigit (static_cast<unsigned char> (d[k]))) {
            --k;
         }
         if (k == idEnd) {
            continue;
         }
         const int id = d.mid (k + 1, idEnd - k).toInt ();
         Lexer lex (d, obj + 3);
         Stored o;
         o.offset = obj;
         o.number = id;
         o.generation = generation;
         o.value = lex.next ();
         lex.skip ();
         int p = lex.pos ();
         if (d.mid (p, 6) == "stream") {
            p += 6;
            if (p < d.size () && d[p] == '\r') {
               ++p;
            }
            if (p < d.size () && d[p] == '\n') {
               ++p;
            }
            const Value &len = o.value["Length"];
            int length = len.is (Value::Number) ? static_cast<int> (len.number) : -1;
            if (length < 0 || p + length > d.size () || d.indexOf ("endstream", p + length) - (p + length) > 4) {
               const int end = d.indexOf ("endstream", p);
               length = end < 0 ? d.size () - p : end - p;
               while (length > 0 && (d[p + length - 1] == '\n' || d[p + length - 1] == '\r')) {
                  --length;
               }
            }
            o.raw = d.mid (p, length);
            o.stream = true;
            at = p + length;
         } else {
            at = p;
         }
         // Encryption and the root: in trailers and in cross-reference streams.
         if (o.value["Type"].is (Value::Name) && o.value["Type"].bytes == "XRef") {
            if (o.value["Root"].is (Value::Ref)) {
               root_ = o.value["Root"];
            }
            encrypted_ = encrypted_ || o.value["Encrypt"].kind != Value::Null;
            if (o.value["Encrypt"].kind != Value::Null) {
               encrypt_ = o.value["Encrypt"];
               id_ = o.value["ID"];
            }
         }
         objects_[id] = o; // a later one (an incremental update) replaces it
      }
      // Trailers of classic cross-reference tables.
      for (int t = d.indexOf ("trailer"); t >= 0; t = d.indexOf ("trailer", t + 7)) {
         Lexer lex (d, t + 7);
         const Value v = lex.next ();
         if (v["Root"].is (Value::Ref)) {
            root_ = v["Root"];
         }
         encrypted_ = encrypted_ || v["Encrypt"].kind != Value::Null;
         if (v["Encrypt"].kind != Value::Null) {
            encrypt_ = v["Encrypt"];
            id_ = v["ID"];
         }
      }
      if (encrypted_) {
         unlock ();
      }
      // Objects inside object streams.
      std::vector<int> streams;
      for (const auto &[id, o] : objects_) {
         if (o.stream && o.value["Type"].is (Value::Name) && o.value["Type"].bytes == "ObjStm") {
            streams.push_back (id);
         }
      }
      for (int sid : streams) {
         const Stored s = objects_[sid];
         const QByteArray body = decode (s);
         const int n = static_cast<int> (s.value["N"].number), first = static_cast<int> (s.value["First"].number);
         if (n <= 0 || first <= 0 || first > body.size ()) {
            continue;
         }
         Lexer head (body);
         std::vector<std::pair<int, int>> entries;
         for (int i = 0; i < n && i < 100000; ++i) {
            const Value num = head.next (), off = head.next ();
            if (!num.is (Value::Number) || !off.is (Value::Number)) {
               break;
            }
            entries.emplace_back (static_cast<int> (num.number), static_cast<int> (off.number));
         }
         for (const auto &[num, off] : entries) {
            if (objects_.count (num) || first + off >= body.size ()) {
               continue;
            }
            Lexer lex (body, first + off);
            Stored o;
            o.offset = s.offset;
            o.number = num;
            o.inObjectStream = true;
            o.value = lex.next ();
            objects_[num] = o;
         }
         // The values point into this body: keep it alive in the object (decoded strings are copies).
      }
      if (root_.kind == Value::Null) {
         for (const auto &[id, o] : objects_) {
            if (o.value["Type"].is (Value::Name) && o.value["Type"].bytes == "Catalog") {
               root_.kind = Value::Ref;
               root_.ref = id;
               break;
            }
         }
      }
   }

   /// The key of the standard security handler, with the empty password that opens most
   /// protected manuals (ISO 32000-2, 7.6.4).
   void unlock ()
   {
      const Value &e = resolve (encrypt_);
      if (!e.is (Value::Dictionary) || e["Filter"].bytes != "Standard") {
         return;
      }
      const int v = static_cast<int> (e["V"].number), r = static_cast<int> (e["R"].number);
      const QByteArray o = resolve (e["O"]).bytes, u = resolve (e["U"]).bytes;
      const Value &ids = resolve (id_);
      const QByteArray id0 = ids.is (Value::Array) && !ids.items.empty () ? resolve (ids.items[0]).bytes : QByteArray ();
      int n = v == 1 ? 5 : (e["Length"].kind == Value::Null ? 5 : static_cast<int> (e["Length"].number) / 8);
      key_.method = Key::Rc4;
      if (v >= 4) {
         const QByteArray filter = e["StmF"].is (Value::Name) ? e["StmF"].bytes : QByteArray ("Identity");
         if (filter == "Identity") {
            key_.method = Key::None;
         } else {
            const Value &cf = resolve (resolve (e["CF"])[filter.constData ()]);
            const QByteArray how = cf["CFM"].bytes;
            key_.method = how == "AESV2" ? Key::Aes128 : how == "AESV3" ? Key::Aes256 : how == "V2" ? Key::Rc4 : Key::None;
            if (how == "None") {
               key_.method = Key::None;
            } else if (how != "AESV2" && how != "AESV3" && how != "V2") {
               return; // a crypt filter of its own
            }
            if (cf["Length"].is (Value::Number)) {
               const int len = static_cast<int> (cf["Length"].number);
               n = len > 32 ? len / 8 : len;
            } else if (key_.method == Key::Aes128) {
               n = 16;
            }
         }
      }
      n = std::max (5, std::min (16, n));
      if (r <= 4) {
         const quint32 p = static_cast<quint32> (static_cast<qint32> (static_cast<qint64> (e["P"].number)));
         QByteArray in = crypt::padding () + o.left (32);
         for (int i = 0; i < 4; ++i) {
            in += static_cast<char> ((p >> (8 * i)) & 0xFF);
         }
         in += id0;
         if (r >= 4 && e["EncryptMetadata"].is (Value::Bool) && !e["EncryptMetadata"].number) {
            in += QByteArray (4, '\xFF');
         }
         QByteArray key = crypt::md5 (in);
         if (r >= 3) {
            for (int i = 0; i < 50; ++i) {
               key = crypt::md5 (key.left (n));
            }
         }
         key = key.left (n);
         // The empty password is right if it gives the U of the file.
         bool right;
         if (r == 2) {
            right = crypt::rc4 (key, crypt::padding ()) == u.left (32);
         } else {
            QByteArray x = crypt::rc4 (key, crypt::md5 (crypt::padding () + id0));
            for (int i = 1; i <= 19; ++i) {
               QByteArray k = key;
               for (char &c : k) {
                  c = static_cast<char> (c ^ i);
               }
               x = crypt::rc4 (k, x);
            }
            right = x == u.left (16);
         }
         if (!right) {
            key_.password = true;
            return;
         }
         key_.key = key;
      } else {
         // Revisions 5 and 6: AES-256.
         const QByteArray ue = resolve (e["UE"]).bytes;
         if (u.size () < 48 || ue.size () < 32) {
            return;
         }
         const QByteArray check = r >= 6 ? crypt::hash6 (QByteArray (), u.mid (32, 8), QByteArray ())
                                          : QCryptographicHash::hash (u.mid (32, 8), QCryptographicHash::Sha256);
         if (check != u.left (32)) {
            key_.password = true;
            return;
         }
         const QByteArray middle = r >= 6 ? crypt::hash6 (QByteArray (), u.mid (40, 8), QByteArray ())
                                          : QCryptographicHash::hash (u.mid (40, 8), QCryptographicHash::Sha256);
         key_.key = crypt::Aes::decryptCbc (middle, ue.left (32), false, QByteArray (16, '\0'));
         if (key_.method != Key::None) {
            key_.method = Key::Aes256;
         }
      }
      key_.ready = true;
   }

   QByteArray decrypt (int number, int generation, const QByteArray &data) const
   {
      if (key_.method == Key::Aes256) {
         return crypt::Aes::decryptCbc (key_.key, data);
      }
      QByteArray in = key_.key;
      for (int i = 0; i < 3; ++i) {
         in += static_cast<char> ((number >> (8 * i)) & 0xFF);
      }
      in += static_cast<char> (generation & 0xFF);
      in += static_cast<char> ((generation >> 8) & 0xFF);
      if (key_.method == Key::Aes128) {
         in += QByteArrayLiteral ("sAlT");
      }
      const QByteArray k = crypt::md5 (in).left (std::min (16, static_cast<int> (key_.key.size ()) + 5));
      return key_.method == Key::Aes128 ? crypt::Aes::decryptCbc (k, data) : crypt::rc4 (k, data);
   }

   struct Key {
      enum Method { None, Rc4, Aes128, Aes256 } method {None};
      QByteArray key;
      bool ready {false};
      bool password {false};
   };

   QByteArray data_;
   std::map<int, Stored> objects_;
   Value root_;
   Value encrypt_, id_;
   Key key_;
   bool encrypted_ {false};
};

// ============================================================================ fonts

/// Unicode of the usual glyph names (/Differences of simple fonts).
QString glyph (const QByteArray &name)
{
   static const std::map<QByteArray, ushort> names = {
      {"space", 0x20}, {"exclam", 0x21}, {"quotedbl", 0x22}, {"numbersign", 0x23}, {"dollar", 0x24}, {"percent", 0x25}, {"ampersand", 0x26},
      {"quotesingle", 0x27}, {"quoteright", 0x2019}, {"parenleft", 0x28}, {"parenright", 0x29}, {"asterisk", 0x2A}, {"plus", 0x2B}, {"comma", 0x2C},
      {"hyphen", 0x2D}, {"minus", 0x2212}, {"period", 0x2E}, {"slash", 0x2F}, {"zero", 0x30}, {"one", 0x31}, {"two", 0x32}, {"three", 0x33},
      {"four", 0x34}, {"five", 0x35}, {"six", 0x36}, {"seven", 0x37}, {"eight", 0x38}, {"nine", 0x39}, {"colon", 0x3A}, {"semicolon", 0x3B},
      {"less", 0x3C}, {"equal", 0x3D}, {"greater", 0x3E}, {"question", 0x3F}, {"at", 0x40}, {"bracketleft", 0x5B}, {"backslash", 0x5C},
      {"bracketright", 0x5D}, {"asciicircum", 0x5E}, {"underscore", 0x5F}, {"grave", 0x60}, {"quoteleft", 0x2018}, {"braceleft", 0x7B},
      {"bar", 0x7C}, {"braceright", 0x7D}, {"asciitilde", 0x7E}, {"bullet", 0x2022}, {"endash", 0x2013}, {"emdash", 0x2014},
      {"quotedblleft", 0x201C}, {"quotedblright", 0x201D}, {"guillemotleft", 0xAB}, {"guillemotright", 0xBB}, {"degree", 0xB0},
      {"plusminus", 0xB1}, {"multiply", 0xD7}, {"divide", 0xF7}, {"mu", 0xB5}, {"section", 0xA7}, {"paragraph", 0xB6}, {"copyright", 0xA9},
      {"registered", 0xAE}, {"trademark", 0x2122}, {"ellipsis", 0x2026}, {"fi", 0xFB01}, {"fl", 0xFB02}, {"germandbls", 0xDF},
      {"exclamdown", 0xA1}, {"questiondown", 0xBF}, {"ordfeminine", 0xAA}, {"ordmasculine", 0xBA}, {"Euro", 0x20AC}, {"nbspace", 0xA0},
   };
   if (name.size () == 1 && std::isalpha (static_cast<unsigned char> (name[0]))) {
      return QString (QChar (name[0]));
   }
   const auto it = names.find (name);
   if (it != names.end ()) {
      return QString (QChar (it->second));
   }
   // Accented letters: aacute, Ntilde, udieresis, ccedilla…
   static const std::map<QByteArray, ushort> marks = {{"acute", 0x0301}, {"grave", 0x0300}, {"circumflex", 0x0302}, {"tilde", 0x0303},
                                                      {"dieresis", 0x0308}, {"ring", 0x030A}, {"cedilla", 0x0327}, {"caron", 0x030C}};
   if (name.size () > 1 && std::isalpha (static_cast<unsigned char> (name[0]))) {
      const auto m = marks.find (name.mid (1));
      if (m != marks.end ()) {
         return QString (QChar (name[0])).append (QChar (m->second)).normalized (QString::NormalizationForm_C);
      }
   }
   if (name.startsWith ("uni") && name.size () >= 7) {
      bool ok = false;
      const uint u = name.mid (3, 4).toUInt (&ok, 16);
      if (ok) {
         return QString (QChar (static_cast<ushort> (u)));
      }
   }
   if (name.startsWith ("u") && name.size () >= 5) {
      bool ok = false;
      const uint u = name.mid (1).toUInt (&ok, 16);
      if (ok && u < 0x110000) {
         return QString::fromUcs4 (&u, 1);
      }
   }
   return QString ();
}

/// A font as text: from its codes to Unicode, and the width of each code.
struct Font {
   bool twoBytes {false};
   std::map<quint32, QString> toUnicode;
   std::array<QString, 256> simple;
   std::map<quint32, double> widths; ///< 1/1000 of the font size
   double defaultWidth {500.0};
};

/// Windows-1252 (WinAnsi) to Unicode for 0x80-0x9F; the rest is Latin-1.
QString winAnsi (int c)
{
   static const ushort high[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                   0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                   0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};
   if (c >= 0x80 && c < 0xA0) {
      return high[c - 0x80] ? QString (QChar (high[c - 0x80])) : QString ();
   }
   return QString (QChar (static_cast<ushort> (c)));
}

QString macRoman (int c)
{
   static const ushort high[128] = {
      0xC4, 0xC5, 0xC7, 0xC9, 0xD1, 0xD6, 0xDC, 0xE1, 0xE0, 0xE2, 0xE4, 0xE3, 0xE5, 0xE7, 0xE9, 0xE8, 0xEA, 0xEB, 0xED, 0xEC, 0xEE, 0xEF,
      0xF1, 0xF3, 0xF2, 0xF4, 0xF6, 0xF5, 0xFA, 0xF9, 0xFB, 0xFC, 0x2020, 0xB0, 0xA2, 0xA3, 0xA7, 0x2022, 0xB6, 0xDF, 0xAE, 0xA9, 0x2122, 0xB4,
      0xA8, 0x2260, 0xC6, 0xD8, 0x221E, 0xB1, 0x2264, 0x2265, 0xA5, 0xB5, 0x2202, 0x2211, 0x220F, 0x3C0, 0x222B, 0xAA, 0xBA, 0x3A9, 0xE6, 0xF8,
      0xBF, 0xA1, 0xAC, 0x221A, 0x192, 0x2248, 0x2206, 0xAB, 0xBB, 0x2026, 0xA0, 0xC0, 0xC3, 0xD5, 0x152, 0x153, 0x2013, 0x2014, 0x201C, 0x201D,
      0x2018, 0x2019, 0xF7, 0x25CA, 0xFF, 0x178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02, 0x2021, 0xB7, 0x201A, 0x201E, 0x2030, 0xC2,
      0xCA, 0xC1, 0xCB, 0xC8, 0xCD, 0xCE, 0xCF, 0xCC, 0xD3, 0xD4, 0xF8FF, 0xD2, 0xDA, 0xDB, 0xD9, 0x131, 0x2C6, 0x2DC, 0xAF, 0x2D8, 0x2D9, 0x2DA,
      0xB8, 0x2DD, 0x2DB, 0x2C7};
   return c < 0x80 ? QString (QChar (static_cast<ushort> (c))) : QString (QChar (high[c - 0x80]));
}

/// ToUnicode CMap: bfchar and bfrange.
void readCMap (const QByteArray &cmap, Font &f)
{
   Lexer lex (cmap);
   std::vector<Value> stack;
   int codeBytes = 0;
   auto unicode = [] (const QByteArray &utf16) {
      QString s;
      for (int i = 0; i + 1 < utf16.size (); i += 2) {
         s += QChar (static_cast<ushort> ((static_cast<unsigned char> (utf16[i]) << 8) | static_cast<unsigned char> (utf16[i + 1])));
      }
      return s;
   };
   auto code = [&] (const QByteArray &b) {
      quint32 c = 0;
      for (char x : b) {
         c = (c << 8) | static_cast<unsigned char> (x);
      }
      codeBytes = std::max (codeBytes, static_cast<int> (b.size ()));
      return c;
   };
   while (!lex.atEnd ()) {
      const Value v = lex.next ();
      if (!v.is (Value::Operator)) {
         stack.push_back (v);
         if (stack.size () > 30000) {
            stack.erase (stack.begin (), stack.begin () + 10000);
         }
         continue;
      }
      if (v.bytes == "endbfchar") {
         for (size_t i = 0; i + 1 < stack.size (); i += 2) {
            if (stack[i].is (Value::String) && stack[i + 1].is (Value::String)) {
               f.toUnicode[code (stack[i].bytes)] = unicode (stack[i + 1].bytes);
            }
         }
      } else if (v.bytes == "endbfrange") {
         for (size_t i = 0; i + 2 < stack.size (); i += 3) {
            if (!stack[i].is (Value::String) || !stack[i + 1].is (Value::String)) {
               continue;
            }
            const quint32 lo = code (stack[i].bytes), hi = code (stack[i + 1].bytes);
            if (hi < lo || hi - lo > 65535) {
               continue;
            }
            if (stack[i + 2].is (Value::Array)) {
               for (quint32 c = lo; c <= hi && c - lo < stack[i + 2].items.size (); ++c) {
                  f.toUnicode[c] = unicode (stack[i + 2].items[c - lo].bytes);
               }
            } else if (stack[i + 2].is (Value::String)) {
               QByteArray dst = stack[i + 2].bytes;
               for (quint32 c = lo; c <= hi; ++c) {
                  f.toUnicode[c] = unicode (dst);
                  // the last byte counts up
                  for (int k = dst.size () - 1; k >= 0; --k) {
                     if (static_cast<unsigned char> (dst[k]) < 0xFF) {
                        dst[k] = static_cast<char> (static_cast<unsigned char> (dst[k]) + 1);
                        break;
                     }
                     dst[k] = 0;
                  }
               }
            }
         }
      } else if (v.bytes == "endcodespacerange") {
         for (const Value &s : stack) {
            if (s.is (Value::String)) {
               codeBytes = std::max (codeBytes, static_cast<int> (s.bytes.size ()));
            }
         }
      }
      stack.clear ();
   }
   if (codeBytes == 2) {
      f.twoBytes = true;
   }
}

Font makeFont (const Pdf &pdf, const Value &fontRef)
{
   Font f;
   const Value &fd = pdf.resolve (fontRef);
   const QByteArray subtype = pdf.resolve (fd["Subtype"]).bytes;
   // Simple fonts: an encoding, then its differences.
   const Value &enc = pdf.resolve (fd["Encoding"]);
   QByteArray base = enc.is (Value::Name) ? enc.bytes : pdf.resolve (enc["BaseEncoding"]).bytes;
   for (int c = 0; c < 256; ++c) {
      f.simple[static_cast<size_t> (c)] = base == "MacRomanEncoding" ? macRoman (c) : winAnsi (c);
   }
   const Value &diff = pdf.resolve (enc["Differences"]);
   if (diff.is (Value::Array)) {
      int c = 0;
      for (const Value &item : diff.items) {
         if (item.is (Value::Number)) {
            c = static_cast<int> (item.number);
         } else if (item.is (Value::Name) && c >= 0 && c < 256) {
            const QString g = glyph (item.bytes);
            if (!g.isEmpty ()) {
               f.simple[static_cast<size_t> (c)] = g;
            }
            ++c;
         }
      }
   }
   // Widths.
   if (subtype == "Type0") {
      f.twoBytes = true;
      const Value &descendants = pdf.resolve (fd["DescendantFonts"]);
      const Value &cid = descendants.is (Value::Array) && !descendants.items.empty () ? pdf.resolve (descendants.items[0]) : Value ();
      if (cid["DW"].is (Value::Number)) {
         f.defaultWidth = cid["DW"].number;
      } else {
         f.defaultWidth = 1000.0;
      }
      const Value &w = pdf.resolve (cid["W"]);
      for (size_t i = 0; i + 1 < w.items.size ();) {
         const quint32 first = static_cast<quint32> (pdf.resolve (w.items[i]).number);
         const Value &next = pdf.resolve (w.items[i + 1]);
         if (next.is (Value::Array)) {
            for (size_t k = 0; k < next.items.size () && k < 65536; ++k) {
               f.widths[first + static_cast<quint32> (k)] = pdf.resolve (next.items[k]).number;
            }
            i += 2;
         } else if (i + 2 < w.items.size ()) {
            const quint32 last = static_cast<quint32> (next.number);
            const double width = pdf.resolve (w.items[i + 2]).number;
            for (quint32 c = first; c <= last && c - first < 65536; ++c) {
               f.widths[c] = width;
            }
            i += 3;
         } else {
            break;
         }
      }
   } else {
      const Value &w = pdf.resolve (fd["Widths"]);
      const int first = static_cast<int> (pdf.resolve (fd["FirstChar"]).number);
      for (size_t k = 0; k < w.items.size () && k < 256; ++k) {
         f.widths[static_cast<quint32> (first) + static_cast<quint32> (k)] = pdf.resolve (w.items[k]).number;
      }
   }
   const QByteArray cmap = pdf.stream (fd["ToUnicode"]);
   if (!cmap.isEmpty ()) {
      readCMap (cmap, f);
      if (subtype == "Type0") {
         f.twoBytes = true;
      }
   }
   return f;
}

// ============================================================================ page text

struct Matrix {
   double a {1}, b {0}, c {0}, d {1}, e {0}, f {0};
   Matrix operator* (const Matrix &m) const
   {
      return Matrix {a * m.a + b * m.c, a * m.b + b * m.d, c * m.a + d * m.c, c * m.b + d * m.d, e * m.a + f * m.c + m.e, e * m.b + f * m.d + m.f};
   }
};

class PageText
{
public:
   PageText (const Pdf &pdf) : pdf_ (pdf) {}

   QString run (const QByteArray &content, const Value &resources)
   {
      interpret (content, resources, Matrix (), 0);
      // Tidy: no spaces at the ends of lines, at most one blank line.
      QStringList lines = out_.split (QLatin1Char ('\n'));
      QStringList tidy;
      int blank = 0;
      for (QString l : lines) {
         l = l.trimmed ();
         if (l.isEmpty ()) {
            if (++blank <= 1 && !tidy.isEmpty ()) {
               tidy << l;
            }
            continue;
         }
         blank = 0;
         tidy << l;
      }
      return tidy.join (QLatin1Char ('\n')).trimmed ();
   }

private:
   const Font &font (const Value &resources, const QByteArray &name)
   {
      const Value &fonts = pdf_.resolve (pdf_.resolve (resources)["Font"]);
      const Value &ref = fonts[name.constData ()];
      const int key = ref.is (Value::Ref) ? ref.ref : -static_cast<int> (qHash (name)) - 1;
      auto it = fonts_.find (key);
      if (it == fonts_.end ()) {
         it = fonts_.emplace (key, makeFont (pdf_, ref)).first;
      }
      return it->second;
   }

   void place (const QString &text, double width)
   {
      // Where this text starts, on the page.
      const Matrix m = tm_ * ctm_;
      const double x = m.e, y = m.f;
      const double size = std::max (1.0, std::abs (fontSize_ * std::sqrt (m.c * m.c + m.d * m.d)));
      if (started_) {
         const double dy = std::abs (y - lastY_);
         if (dy > 0.5 * size) {
            out_ += dy > 1.8 * size ? QStringLiteral ("\n\n") : QStringLiteral ("\n");
         } else if (x > lastX_ + 0.18 * size && !out_.endsWith (QLatin1Char (' ')) && !text.startsWith (QLatin1Char (' '))) {
            out_ += QLatin1Char (' ');
         } else if (x < lastX_ - 4.0 * size) {
            out_ += QLatin1Char ('\n'); // back to the left: a new line
         }
      }
      out_ += text;
      // Where it ends.
      tm_ = Matrix {1, 0, 0, 1, width, 0} * tm_;
      const Matrix e = tm_ * ctm_;
      lastX_ = e.e;
      lastY_ = e.f;
      started_ = true;
   }

   void show (const QByteArray &bytes, const Font *f, const Value & /*resources*/)
   {
      if (!f) {
         return;
      }
      QString text;
      double width = 0.0;
      const int step = f->twoBytes ? 2 : 1;
      for (int i = 0; i + step - 1 < bytes.size (); i += step) {
         const quint32 code = step == 2 ? (static_cast<quint32> (static_cast<unsigned char> (bytes[i])) << 8) | static_cast<unsigned char> (bytes[i + 1])
                                        : static_cast<unsigned char> (bytes[i]);
         const auto u = f->toUnicode.find (code);
         QString s;
         if (u != f->toUnicode.end ()) {
            s = u->second;
         } else if (!f->twoBytes) {
            s = f->simple[code & 0xFF];
         }
         s.remove (QChar (0));
         // Some writers map the space glyph to a tab; ligatures (ﬁ, ﬀ…) are read as their letters.
         for (QChar &c : s) {
            if (c == QLatin1Char ('\t') || c == QChar (0xA0)) {
               c = QLatin1Char (' ');
            }
         }
         for (int k = 0; k < s.size (); ++k) {
            if (s[k].unicode () >= 0xFB00 && s[k].unicode () <= 0xFB06) {
               const QString plain = QString (s[k]).normalized (QString::NormalizationForm_KC);
               s.replace (k, 1, plain);
               k += plain.size () - 1;
            }
         }
         text += s;
         const auto w = f->widths.find (code);
         const double gw = w != f->widths.end () ? w->second : f->defaultWidth;
         width += (gw / 1000.0 * fontSize_ + charSpacing_ + (s == QLatin1String (" ") ? wordSpacing_ : 0.0)) * scale_;
      }
      place (text, width);
   }

   void interpret (const QByteArray &content, const Value &resources, const Matrix &base, int depth)
   {
      if (depth > 6 || content.isEmpty ()) {
         return;
      }
      ctm_ = base;
      std::vector<Matrix> saved;
      Lexer lex (content);
      std::vector<Value> ops;
      const Font *current = nullptr;
      int steps = 0;
      while (!lex.atEnd () && ++steps < 5000000) {
         Value v = lex.next ();
         if (!v.is (Value::Operator)) {
            ops.push_back (std::move (v));
            if (ops.size () > 4096) {
               ops.erase (ops.begin (), ops.begin () + 2048);
            }
            continue;
         }
         const QByteArray &op = v.bytes;
         auto num = [&] (size_t fromEnd) { return ops.size () >= fromEnd ? ops[ops.size () - fromEnd].number : 0.0; };
         if (op == "BT") {
            tm_ = tlm_ = Matrix ();
         } else if (op == "q") {
            saved.push_back (ctm_);
         } else if (op == "Q") {
            if (!saved.empty ()) {
               ctm_ = saved.back ();
               saved.pop_back ();
            }
         } else if (op == "cm" && ops.size () >= 6) {
            ctm_ = Matrix {num (6), num (5), num (4), num (3), num (2), num (1)} * ctm_;
         } else if (op == "Tf" && ops.size () >= 2) {
            fontSize_ = num (1);
            current = &font (resources, ops[ops.size () - 2].bytes);
         } else if (op == "Tc") {
            charSpacing_ = num (1);
         } else if (op == "Tw") {
            wordSpacing_ = num (1);
         } else if (op == "Tz") {
            scale_ = num (1) / 100.0;
         } else if (op == "TL") {
            leading_ = num (1);
         } else if (op == "Td" || op == "TD") {
            if (op == "TD") {
               leading_ = -num (1);
            }
            tlm_ = Matrix {1, 0, 0, 1, num (2), num (1)} * tlm_;
            tm_ = tlm_;
         } else if (op == "Tm" && ops.size () >= 6) {
            tlm_ = tm_ = Matrix {num (6), num (5), num (4), num (3), num (2), num (1)};
         } else if (op == "T*") {
            tlm_ = Matrix {1, 0, 0, 1, 0, -leading_} * tlm_;
            tm_ = tlm_;
         } else if (op == "Tj" && !ops.empty ()) {
            show (ops.back ().bytes, current, resources);
         } else if ((op == "'" || op == "\"") && !ops.empty ()) {
            tlm_ = Matrix {1, 0, 0, 1, 0, -leading_} * tlm_;
            tm_ = tlm_;
            show (ops.back ().bytes, current, resources);
         } else if (op == "TJ" && !ops.empty () && ops.back ().is (Value::Array)) {
            for (const Value &item : ops.back ().items) {
               if (item.is (Value::String)) {
                  show (item.bytes, current, resources);
               } else if (item.is (Value::Number)) {
                  const double dx = -item.number / 1000.0 * fontSize_ * scale_;
                  if (item.number < -250 && !out_.endsWith (QLatin1Char (' '))) {
                     out_ += QLatin1Char (' ');
                  }
                  tm_ = Matrix {1, 0, 0, 1, dx, 0} * tm_;
               }
            }
         } else if (op == "Do" && !ops.empty () && ops.back ().is (Value::Name)) {
            const Value &xobjects = pdf_.resolve (pdf_.resolve (resources)["XObject"]);
            const Value &ref = xobjects[ops.back ().bytes.constData ()];
            const Value &x = pdf_.resolve (ref);
            if (x["Subtype"].is (Value::Name) && x["Subtype"].bytes == "Form" && ref.is (Value::Ref) && formsSeen_.insert (ref.ref).second) {
               Matrix m;
               const Value &mm = pdf_.resolve (x["Matrix"]);
               if (mm.is (Value::Array) && mm.items.size () == 6) {
                  m = Matrix {mm.items[0].number, mm.items[1].number, mm.items[2].number, mm.items[3].number, mm.items[4].number, mm.items[5].number};
               }
               const Matrix keepCtm = ctm_, keepTm = tm_, keepTlm = tlm_;
               const double keepSize = fontSize_;
               const Value inner = x["Resources"].kind == Value::Null ? resources : x["Resources"];
               interpret (pdf_.stream (ref), inner, m * ctm_, depth + 1);
               ctm_ = keepCtm;
               tm_ = keepTm;
               tlm_ = keepTlm;
               fontSize_ = keepSize;
               formsSeen_.erase (ref.ref);
            }
         } else if (op == "BI") {
            // Inline image: its data runs to "EI".
            const int at = lex.pos ();
            int end = content.indexOf ("EI", content.indexOf ("ID", at) + 2);
            while (end > 0 && end + 2 < content.size () && !isWhite (content[end + 2])) {
               end = content.indexOf ("EI", end + 2);
            }
            lex.seek (end < 0 ? content.size () : end + 2);
         }
         ops.clear ();
      }
   }

   const Pdf &pdf_;
   std::unordered_map<int, Font> fonts_;
   std::set<int> formsSeen_;
   QString out_;
   Matrix ctm_, tm_, tlm_;
   double fontSize_ {10.0}, charSpacing_ {0.0}, wordSpacing_ {0.0}, scale_ {1.0}, leading_ {0.0};
   double lastX_ {0.0}, lastY_ {0.0};
   bool started_ {false};
};

ManualText::Result viaPdftotext (const QString &path)
{
   ManualText::Result r;
#if !QT_CONFIG(process)
   (void) path; // no other programs to run (a web browser): the PDF is read by Nestalis itself
   return r;
#else
   const QString tool = QStandardPaths::findExecutable (QStringLiteral ("pdftotext"));
   if (tool.isEmpty ()) {
      return r;
   }
   QProcess p;
   p.start (tool, {QStringLiteral ("-enc"), QStringLiteral ("UTF-8"), QStringLiteral ("-layout"), path, QStringLiteral ("-")});
   if (!p.waitForFinished (180000) || p.exitCode () != 0) {
      return r;
   }
   const QString text = QString::fromUtf8 (p.readAllStandardOutput ());
   QStringList pages = text.split (QLatin1Char ('\f'));
   if (pages.size () > 1 && pages.last ().trimmed ().isEmpty ()) {
      pages.removeLast (); // pdftotext ends every page with a form feed, the last one too
   }
   for (int i = 0; i < pages.size (); ++i) {
      const QString t = pages[i].trimmed ();
      if (!t.isEmpty ()) {
         r.pages.push_back (nestalis::ManualPage {i + 1, t.toStdString ()});
      }
   }
   r.pagesInFile = static_cast<int> (pages.size ());
   r.how = QStringLiteral ("pdftotext");
   return r;
#endif
}
} // namespace

int ManualText::Result::characters () const
{
   int n = 0;
   for (const auto &p : pages) {
      n += static_cast<int> (p.text.size ());
   }
   return n;
}

ManualText::Result ManualText::fromPdf (const QByteArray &bytes)
{
   Result r;
   r.how = QStringLiteral ("PDF");
   if (!bytes.startsWith ("%PDF") && bytes.indexOf ("%PDF") < 0) {
      r.error = T ("It is not a PDF file.");
      return r;
   }
   const Pdf pdf (bytes);
   r.encrypted = pdf.encrypted ();
   const std::vector<Pdf::Page> pages = pdf.pages ();
   r.pagesInFile = static_cast<int> (pages.size ());
   int withImages = 0;
   for (size_t i = 0; i < pages.size (); ++i) {
      const Value &contents = pdf.resolve (pages[i].dict["Contents"]);
      QByteArray content;
      if (contents.is (Value::Array)) {
         for (const Value &c : contents.items) {
            content += pdf.stream (c) + '\n';
         }
      } else {
         content = pdf.stream (pages[i].dict["Contents"]);
      }
      if (content.contains (" Do") || content.contains ("\nDo") || content.contains ("BI")) {
         ++withImages;
      }
      PageText text (pdf);
      const QString t = pdf.locked () ? QString () : text.run (content, pages[i].resources);
      if (!t.trimmed ().isEmpty ()) {
         r.pages.push_back (nestalis::ManualPage {static_cast<int> (i) + 1, t.toStdString ()});
      }
   }
   if (pdf.locked ()) {
      r.pages.clear ();
      r.error = pdf.needsPassword () ? T ("The PDF needs a password to be opened. Open it in a PDF reader with its password and print it to a new PDF, then read that one.")
                                     : T ("The PDF is protected. Open it in a PDF reader and print it to a new PDF (or save it as text), then read that one.");
   } else if (r.pagesInFile > 0 && r.pages.size () * 4 < static_cast<size_t> (r.pagesInFile) && withImages * 2 >= r.pagesInFile) {
      r.scanned = true;
      r.error = T ("The pages of this PDF are pictures (a scanned manual): there is no text to read. A PDF reader with text "
                   "recognition (OCR) can make one with text.");
   } else if (r.pages.empty ()) {
      r.error = T ("No text was found in this PDF.");
   }
   return r;
}

ManualText::Result ManualText::fromText (const QString &text)
{
   Result r;
   r.how = QStringLiteral ("text");
   QStringList chunks = text.split (QLatin1Char ('\f'));
   if (chunks.size () == 1) {
      // No page breaks: pages of 60 lines, so that a quote can still say where it is.
      const QStringList lines = text.split (QLatin1Char ('\n'));
      chunks.clear ();
      for (int i = 0; i < lines.size (); i += 60) {
         chunks << lines.mid (i, 60).join (QLatin1Char ('\n'));
      }
   }
   for (int i = 0; i < chunks.size (); ++i) {
      const QString t = chunks[i].trimmed ();
      if (!t.isEmpty ()) {
         r.pages.push_back (nestalis::ManualPage {i + 1, t.toStdString ()});
      }
   }
   r.pagesInFile = static_cast<int> (chunks.size ());
   if (r.pages.empty ()) {
      r.error = T ("The file has no text.");
   }
   return r;
}

ManualText::Result ManualText::read (const QString &path)
{
   QFile f (path);
   if (!f.open (QIODevice::ReadOnly)) {
      Result r;
      r.error = T ("Could not open %1.").arg (QFileInfo (path).fileName ());
      return r;
   }
   if (f.size () > 400LL * 1024 * 1024) {
      Result r;
      r.error = T ("The file is too big (over 400 MB).");
      return r;
   }
   const QByteArray bytes = f.readAll ();
   const QString suffix = QFileInfo (path).suffix ().toLower ();
   if (bytes.startsWith ("%PDF") || suffix == QLatin1String ("pdf")) {
      Result r = fromPdf (bytes);
      // Protected, or hardly any text: the system's pdftotext may do better.
      if ((r.encrypted && r.pages.empty ()) || (r.characters () < 200 * std::max (1, r.pagesInFile) / 10 && !r.scanned)) {
         Result other = viaPdftotext (path);
         if (other.characters () > r.characters ()) {
            return other;
         }
      }
      return r;
   }
   if (suffix == QLatin1String ("html") || suffix == QLatin1String ("htm")) {
      QTextDocument doc;
      doc.setHtml (QString::fromUtf8 (bytes));
      Result r = fromText (doc.toPlainText ());
      r.how = QStringLiteral ("HTML");
      return r;
   }
   QString text = QString::fromUtf8 (bytes);
   if (text.contains (QChar::ReplacementCharacter)) {
      text = QString::fromLatin1 (bytes); // an old text file in Latin-1 / Windows-1252
   }
   return fromText (text);
}
