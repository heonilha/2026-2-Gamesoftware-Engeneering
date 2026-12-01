#pragma once

#include <string>
#include <utility>
#include <vector>

// A small JSON document model for the save file: parse, inspect, build, print.
// Objects keep their key order (stable, diff-friendly saves); numbers are doubles, which hold
// every int and the 32-bit world seed exactly. Strings are UTF-8.
class Json
{
public:
	enum class Type { Null, Bool, Number, String, Array, Object };

	Json() = default;
	Json(bool v) : m_Type(Type::Bool), m_Bool(v) {}
	Json(int v) : m_Type(Type::Number), m_Num(v) {}
	Json(unsigned v) : m_Type(Type::Number), m_Num(v) {}
	Json(long long v) : m_Type(Type::Number), m_Num((double)v) {}
	Json(unsigned long long v) : m_Type(Type::Number), m_Num((double)v) {}
	Json(float v) : m_Type(Type::Number), m_Num(v), m_Single(true) {}
	Json(double v) : m_Type(Type::Number), m_Num(v) {}
	Json(const char* v) : m_Type(Type::String), m_Str(v) {}
	Json(const std::string& v) : m_Type(Type::String), m_Str(v) {}
	static Json MakeArray();
	static Json MakeObject();

	Type GetType() const { return m_Type; }
	bool IsNull() const { return m_Type == Type::Null; }
	bool IsNumber() const { return m_Type == Type::Number; }
	bool IsString() const { return m_Type == Type::String; }
	bool IsArray() const { return m_Type == Type::Array; }
	bool IsObject() const { return m_Type == Type::Object; }

	// scalar reads with a fallback for missing / mistyped values (a hand-edited save never crashes)
	double Num(double def = 0.0) const { return m_Type == Type::Number ? m_Num : def; }
	int Int(int def = 0) const { return m_Type == Type::Number ? (int)m_Num : def; }
	float Float(float def = 0.f) const { return m_Type == Type::Number ? (float)m_Num : def; }
	bool Bool(bool def = false) const { return m_Type == Type::Bool ? m_Bool : m_Type == Type::Number ? m_Num != 0.0 : def; }
	const std::string& Str() const;

	// arrays
	size_t Size() const { return m_Type == Type::Array ? m_Items.size() : 0; }
	const Json& At(size_t i) const;
	const std::vector<Json>& Items() const { return m_Items; }
	Json& Push(Json v);

	// objects: Get returns a null value for a missing key
	const Json& Get(const std::string& key) const;
	const Json* Find(const std::string& key) const;
	Json& Set(const std::string& key, Json v);   // replaces an existing key in place
	bool Remove(const std::string& key);
	const std::vector<std::pair<std::string, Json>>& Members() const { return m_Members; }

	// Pretty printed with two-space indents; arrays of plain values stay on one line.
	std::string Dump() const;
	static bool Parse(const std::string& text, Json& out, std::string* error = nullptr);

private:
	void DumpTo(std::string& out, int depth) const;

	Type m_Type = Type::Null;
	bool m_Bool = false;
	double m_Num = 0.0;
	bool m_Single = false;   // came from a float: printed with float precision
	std::string m_Str;
	std::vector<Json> m_Items;
	std::vector<std::pair<std::string, Json>> m_Members;
};
