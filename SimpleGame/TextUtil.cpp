#include "stdafx.h"
#include "TextUtil.h"

#include <fstream>
#include <sstream>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace TextUtil
{
	std::string Trim(const std::string& s)
	{
		const char* ws = " \t\r\n";
		const size_t b = s.find_first_not_of(ws);
		if (b == std::string::npos)
			return "";
		const size_t e = s.find_last_not_of(ws);
		return s.substr(b, e - b + 1);
	}

	std::vector<std::string> Split(const std::string& s, char sep)
	{
		std::vector<std::string> out;
		std::stringstream ss(s);
		std::string item;
		while (std::getline(ss, item, sep))
			out.push_back(Trim(item));
		return out;
	}

	std::wstring Utf8ToWide(const std::string& s)
	{
		if (s.empty())
			return L"";
		const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
		std::wstring w(n, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
		size_t pos = 0;
		while ((pos = w.find(L"\\n", pos)) != std::wstring::npos)
		{
			w.replace(pos, 2, L"\n");
			++pos;
		}
		return w;
	}

	std::string ReadUtf8File(const std::string& path, bool* ok)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file)
		{
			if (ok)
				*ok = false;
			return "";
		}
		std::stringstream buffer;
		buffer << file.rdbuf();
		std::string content = buffer.str();
		if (content.size() >= 3 && (unsigned char)content[0] == 0xEF && (unsigned char)content[1] == 0xBB && (unsigned char)content[2] == 0xBF)
			content = content.substr(3);
		if (ok)
			*ok = true;
		return content;
	}
}
