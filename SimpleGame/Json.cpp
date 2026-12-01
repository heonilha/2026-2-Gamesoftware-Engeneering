#include "stdafx.h"
#include "Json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
	const Json& NullJson()
	{
		static const Json n;
		return n;
	}

	const std::string& EmptyString()
	{
		static const std::string s;
		return s;
	}

	void AppendUtf8(std::string& out, unsigned cp)
	{
		if (cp < 0x80)
			out += (char)cp;
		else if (cp < 0x800)
		{
			out += (char)(0xC0 | (cp >> 6));
			out += (char)(0x80 | (cp & 0x3F));
		}
		else if (cp < 0x10000)
		{
			out += (char)(0xE0 | (cp >> 12));
			out += (char)(0x80 | ((cp >> 6) & 0x3F));
			out += (char)(0x80 | (cp & 0x3F));
		}
		else
		{
			out += (char)(0xF0 | (cp >> 18));
			out += (char)(0x80 | ((cp >> 12) & 0x3F));
			out += (char)(0x80 | ((cp >> 6) & 0x3F));
			out += (char)(0x80 | (cp & 0x3F));
		}
	}

	void DumpString(std::string& out, const std::string& s)
	{
		out += '"';
		for (unsigned char c : s)
		{
			switch (c)
			{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (c < 0x20)
				{
					char buf[8];
					sprintf_s(buf, "\\u%04x", c);
					out += buf;
				}
				else
					out += (char)c;   // UTF-8 passes through unescaped
			}
		}
		out += '"';
	}

	class Parser
	{
	public:
		explicit Parser(const std::string& s) : m_S(s) {}

		bool Run(Json& out, std::string* error)
		{
			if (m_S.size() >= 3 && (unsigned char)m_S[0] == 0xEF && (unsigned char)m_S[1] == 0xBB && (unsigned char)m_S[2] == 0xBF)
				m_P = 3;   // UTF-8 BOM
			const bool ok = Value(out, 0) && (Skip(), m_P == m_S.size());
			if (!ok && error)
				*error = (m_Err.empty() ? std::string("trailing characters") : m_Err) + " at byte " + std::to_string(m_P);
			return ok;
		}

	private:
		void Skip()
		{
			while (m_P < m_S.size() && (m_S[m_P] == ' ' || m_S[m_P] == '\t' || m_S[m_P] == '\n' || m_S[m_P] == '\r'))
				++m_P;
		}
		bool Fail(const char* what)
		{
			if (m_Err.empty())
				m_Err = what;
			return false;
		}
		bool Literal(const char* word)
		{
			size_t n = 0;
			while (word[n])
				++n;
			if (m_S.compare(m_P, n, word) != 0)
				return Fail("unknown literal");
			m_P += n;
			return true;
		}
		bool Hex4(unsigned& v)
		{
			if (m_P + 4 > m_S.size())
				return Fail("short \\u escape");
			v = 0;
			for (int i = 0; i < 4; ++i)
			{
				const char c = m_S[m_P++];
				v <<= 4;
				if (c >= '0' && c <= '9') v |= c - '0';
				else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
				else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
				else return Fail("bad \\u escape");
			}
			return true;
		}
		bool String(std::string& out)
		{
			++m_P;   // opening quote
			while (m_P < m_S.size())
			{
				const char c = m_S[m_P++];
				if (c == '"')
					return true;
				if (c != '\\')
				{
					out += c;
					continue;
				}
				if (m_P >= m_S.size())
					break;
				const char e = m_S[m_P++];
				switch (e)
				{
				case '"': out += '"'; break;
				case '\\': out += '\\'; break;
				case '/': out += '/'; break;
				case 'b': out += '\b'; break;
				case 'f': out += '\f'; break;
				case 'n': out += '\n'; break;
				case 'r': out += '\r'; break;
				case 't': out += '\t'; break;
				case 'u':
				{
					unsigned cp = 0;
					if (!Hex4(cp))
						return false;
					if (cp >= 0xD800 && cp < 0xDC00 && m_P + 6 <= m_S.size() && m_S[m_P] == '\\' && m_S[m_P + 1] == 'u')
					{
						m_P += 2;
						unsigned lo = 0;
						if (!Hex4(lo))
							return false;
						cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
					}
					AppendUtf8(out, cp);
					break;
				}
				default:
					return Fail("bad escape");
				}
			}
			return Fail("unterminated string");
		}
		bool Value(Json& out, int depth)
		{
			if (depth > 64)
				return Fail("nested too deep");
			Skip();
			if (m_P >= m_S.size())
				return Fail("unexpected end");
			const char c = m_S[m_P];
			if (c == '{')
			{
				++m_P;
				out = Json::MakeObject();
				Skip();
				if (m_P < m_S.size() && m_S[m_P] == '}')
				{
					++m_P;
					return true;
				}
				for (;;)
				{
					Skip();
					if (m_P >= m_S.size() || m_S[m_P] != '"')
						return Fail("expected a key");
					std::string key;
					if (!String(key))
						return false;
					Skip();
					if (m_P >= m_S.size() || m_S[m_P] != ':')
						return Fail("expected ':'");
					++m_P;
					Json v;
					if (!Value(v, depth + 1))
						return false;
					out.Set(key, std::move(v));
					Skip();
					if (m_P < m_S.size() && m_S[m_P] == ',')
					{
						++m_P;
						continue;
					}
					if (m_P < m_S.size() && m_S[m_P] == '}')
					{
						++m_P;
						return true;
					}
					return Fail("expected ',' or '}'");
				}
			}
			if (c == '[')
			{
				++m_P;
				out = Json::MakeArray();
				Skip();
				if (m_P < m_S.size() && m_S[m_P] == ']')
				{
					++m_P;
					return true;
				}
				for (;;)
				{
					Json v;
					if (!Value(v, depth + 1))
						return false;
					out.Push(std::move(v));
					Skip();
					if (m_P < m_S.size() && m_S[m_P] == ',')
					{
						++m_P;
						continue;
					}
					if (m_P < m_S.size() && m_S[m_P] == ']')
					{
						++m_P;
						return true;
					}
					return Fail("expected ',' or ']'");
				}
			}
			if (c == '"')
			{
				std::string s;
				if (!String(s))
					return false;
				out = Json(s);
				return true;
			}
			if (c == 't')
			{
				out = Json(true);
				return Literal("true");
			}
			if (c == 'f')
			{
				out = Json(false);
				return Literal("false");
			}
			if (c == 'n')
			{
				out = Json();
				return Literal("null");
			}
			const char* begin = m_S.c_str() + m_P;
			char* end = nullptr;
			const double v = strtod(begin, &end);
			if (end == begin)
				return Fail("unexpected character");
			m_P += end - begin;
			out = Json(v);
			return true;
		}

		const std::string& m_S;
		size_t m_P = 0;
		std::string m_Err;
	};
}

Json Json::MakeArray()
{
	Json j;
	j.m_Type = Type::Array;
	return j;
}

Json Json::MakeObject()
{
	Json j;
	j.m_Type = Type::Object;
	return j;
}

const std::string& Json::Str() const
{
	return m_Type == Type::String ? m_Str : EmptyString();
}

const Json& Json::At(size_t i) const
{
	return m_Type == Type::Array && i < m_Items.size() ? m_Items[i] : NullJson();
}

Json& Json::Push(Json v)
{
	if (m_Type != Type::Array)
	{
		*this = MakeArray();
	}
	m_Items.push_back(std::move(v));
	return m_Items.back();
}

const Json* Json::Find(const std::string& key) const
{
	if (m_Type != Type::Object)
		return nullptr;
	for (const auto& m : m_Members)
		if (m.first == key)
			return &m.second;
	return nullptr;
}

const Json& Json::Get(const std::string& key) const
{
	const Json* j = Find(key);
	return j ? *j : NullJson();
}

Json& Json::Set(const std::string& key, Json v)
{
	if (m_Type != Type::Object)
		*this = MakeObject();
	for (auto& m : m_Members)
		if (m.first == key)
		{
			m.second = std::move(v);
			return m.second;
		}
	m_Members.push_back({ key, std::move(v) });
	return m_Members.back().second;
}

bool Json::Remove(const std::string& key)
{
	for (size_t i = 0; i < m_Members.size(); ++i)
		if (m_Members[i].first == key)
		{
			m_Members.erase(m_Members.begin() + i);
			return true;
		}
	return false;
}

void Json::DumpTo(std::string& out, int depth) const
{
	auto indent = [&](int d) {
		out += '\n';
		out.append(d * 2, ' ');
	};
	switch (m_Type)
	{
	case Type::Null: out += "null"; break;
	case Type::Bool: out += m_Bool ? "true" : "false"; break;
	case Type::Number:
	{
		char buf[40];
		if (!std::isfinite(m_Num))
			sprintf_s(buf, "0");
		else if (m_Num == std::floor(m_Num) && std::fabs(m_Num) < 9.0e15)
			sprintf_s(buf, "%.0f", m_Num);
		else
			sprintf_s(buf, m_Single ? "%.9g" : "%.17g", m_Num);   // round-trips exactly
		out += buf;
		break;
	}
	case Type::String: DumpString(out, m_Str); break;
	case Type::Array:
	{
		bool flat = true;
		for (const Json& j : m_Items)
			if (j.IsArray() || j.IsObject())
				flat = false;
		out += '[';
		for (size_t i = 0; i < m_Items.size(); ++i)
		{
			if (i)
				out += flat ? ", " : ",";
			if (!flat)
				indent(depth + 1);
			m_Items[i].DumpTo(out, depth + 1);
		}
		if (!flat && !m_Items.empty())
			indent(depth);
		out += ']';
		break;
	}
	case Type::Object:
	{
		out += '{';
		for (size_t i = 0; i < m_Members.size(); ++i)
		{
			if (i)
				out += ',';
			indent(depth + 1);
			DumpString(out, m_Members[i].first);
			out += ": ";
			m_Members[i].second.DumpTo(out, depth + 1);
		}
		if (!m_Members.empty())
			indent(depth);
		out += '}';
		break;
	}
	}
}

std::string Json::Dump() const
{
	std::string out;
	DumpTo(out, 0);
	out += '\n';
	return out;
}

bool Json::Parse(const std::string& text, Json& out, std::string* error)
{
	Json result;
	Parser p(text);
	if (!p.Run(result, error))
		return false;
	out = std::move(result);
	return true;
}
