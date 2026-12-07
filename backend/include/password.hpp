#pragma once
#include <string>

namespace pakcare {
std::string createPasswordHash(const std::string& password);
bool verifyPassword(const std::string& password, const std::string& stored);
}
