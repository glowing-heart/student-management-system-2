#pragma once
#include <string>

// Zero-dependency FIPS 180-4 SHA-256 + salted password hashing
std::string sha256Hex(const std::string& input);
std::string hashPasswordSalted(const std::string& plain);
bool verifyPassword(const std::string& plain, const std::string& stored, bool& needsUpgrade);
bool constantTimeEquals(const std::string& a, const std::string& b);
