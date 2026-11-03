#pragma once

#include <string>
#include <vector>

namespace TextUtil
{
	std::string Trim(const std::string& s);
	std::vector<std::string> Split(const std::string& s, char sep);
	// Converts UTF-8 to UTF-16 and turns the two-character sequence "\n" into a newline.
	std::wstring Utf8ToWide(const std::string& s);
	std::string WideToUtf8(const std::wstring& s);
	std::string ReadUtf8File(const std::string& path, bool* ok);
}
