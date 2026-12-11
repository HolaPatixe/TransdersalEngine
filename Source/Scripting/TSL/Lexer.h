#pragma once

#include "Token.h"
#include <string>
#include <vector>

namespace Transdersal::Scripting::TSL {

std::vector<Token> Tokenize(std::string source, std::string fileName, std::string* error = nullptr);

} // namespace Transdersal::Scripting::TSL
