// DxfToSvgConverter.hpp
#pragma once
#include "Export.hpp"
#include <string>

namespace nestalis
{

struct NESTALIS_API DxfToSvgConverter {
   static std::string convert (const std::string &filepath);
};

} // namespace nestalis