#pragma once
#include <list>
#include <unordered_map>
#include <utility>

namespace nestalis
{

template <typename Key, typename Value> class LruCache
{
public:
   explicit LruCache (size_t capacity)
      : cap (capacity)
   {
   }

   bool contains (const Key &k) const { return map.find (k) != map.end (); }

   void put (const Key &k, const Value &v)
   {
      if (auto it = map.find (k); it != map.end ()) {
         items.erase (it->second);
         map.erase (it);
      }
      items.push_front ({k, v});
      map[k] = items.begin ();
      if (items.size () > cap) {
         auto last = items.end ();
         --last;
         map.erase (last->first);
         items.pop_back ();
      }
   }

   bool get (const Key &k, Value &out)
   {
      auto it = map.find (k);
      if (it == map.end ()) {
         return false;
      }
      items.splice (items.begin (), items, it->second);
      out = it->second->second;
      return true;
   }

private:
   size_t cap;
   std::list<std::pair<Key, Value>> items;
   std::unordered_map<Key, typename std::list<std::pair<Key, Value>>::iterator> map;
};

} // namespace nestalis