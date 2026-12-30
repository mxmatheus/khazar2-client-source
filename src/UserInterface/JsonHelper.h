#pragma once

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace jsonHelper
{
	struct JsonValue
	{
		enum class Type { Null, Int, String };
		Type type = Type::Null;
		int64_t intVal = 0;
		std::string strVal;
	};

	using JsonObject = std::unordered_map<std::string, JsonValue>;
	using JsonArray = std::vector<JsonObject>;

	inline void SkipWs(const std::string& s, size_t& pos)
	{
		while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos])))
			++pos;
	}

	inline bool ParseString(const std::string& s, size_t& pos, std::string& out)
	{
		SkipWs(s, pos);
		if (pos >= s.size() || s[pos] != '"')
			return false;
		++pos;
		out.clear();
		while (pos < s.size())
		{
			char c = s[pos++];
			if (c == '\\' && pos < s.size())
			{
				char esc = s[pos++];
				switch (esc)
				{
				case '"': out.push_back('"'); break;
				case '\\': out.push_back('\\'); break;
				case '/': out.push_back('/'); break;
				case 'n': out.push_back('\n'); break;
				case 'r': out.push_back('\r'); break;
				case 't': out.push_back('\t'); break;
				default: out.push_back(esc); break;
				}
			}
			else if (c == '"')
			{
				return true;
			}
			else
			{
				out.push_back(c);
			}
		}
		return false;
	}

	inline bool ParseObject(const std::string& s, size_t& pos, JsonObject& out)
	{
		SkipWs(s, pos);
		if (pos >= s.size() || s[pos] != '{')
			return false;
		++pos;
		out.clear();
		while (pos < s.size())
		{
			SkipWs(s, pos);
			if (pos < s.size() && s[pos] == '}')
			{
				++pos;
				return true;
			}
			std::string key;
			if (!ParseString(s, pos, key))
				return false;
			SkipWs(s, pos);
			if (pos >= s.size() || s[pos] != ':')
				return false;
			++pos;
			SkipWs(s, pos);
			if (pos >= s.size())
				return false;

			JsonValue val;
			if (s[pos] == '"')
			{
				val.type = JsonValue::Type::String;
				if (!ParseString(s, pos, val.strVal))
					return false;
			}
			else if (s[pos] == '-' || std::isdigit(static_cast<unsigned char>(s[pos])))
			{
				val.type = JsonValue::Type::Int;
				char* endPtr = nullptr;
				val.intVal = std::strtoll(s.c_str() + pos, &endPtr, 10);
				if (endPtr == s.c_str() + pos)
					return false;
				pos = static_cast<size_t>(endPtr - s.c_str());
			}
			else if (s.compare(pos, 4, "null") == 0)
			{
				val.type = JsonValue::Type::Null;
				pos += 4;
			}
			else if (s.compare(pos, 4, "true") == 0)
			{
				val.type = JsonValue::Type::Int;
				val.intVal = 1;
				pos += 4;
			}
			else if (s.compare(pos, 5, "false") == 0)
			{
				val.type = JsonValue::Type::Int;
				val.intVal = 0;
				pos += 5;
			}
			else
			{
				return false;
			}
			out[std::move(key)] = std::move(val);
			SkipWs(s, pos);
			if (pos < s.size() && s[pos] == ',')
				++pos;
			else if (pos < s.size() && s[pos] == '}')
			{
				++pos;
				return true;
			}
		}
		return false;
	}

	inline bool ParseArray(const std::string& s, JsonArray& out)
	{
		size_t pos = 0;
		SkipWs(s, pos);
		if (pos >= s.size() || s[pos] != '[')
			return false;
		++pos;
		out.clear();
		while (pos < s.size())
		{
			SkipWs(s, pos);
			if (pos < s.size() && s[pos] == ']')
			{
				++pos;
				return true;
			}
			JsonObject obj;
			if (!ParseObject(s, pos, obj))
				return false;
			out.push_back(std::move(obj));
			SkipWs(s, pos);
			if (pos < s.size() && s[pos] == ',')
				++pos;
			else if (pos < s.size() && s[pos] == ']')
			{
				++pos;
				return true;
			}
		}
		return false;
	}

	inline std::string EscapeString(const std::string& s)
	{
		std::string out;
		out.reserve(s.size() + 2);
		out.push_back('"');
		for (char c : s)
		{
			switch (c)
			{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default: out.push_back(c); break;
			}
		}
		out.push_back('"');
		return out;
	}

	inline std::string SerializeArray(const JsonArray& arr)
	{
		std::string out;
		out.push_back('[');
		for (size_t i = 0; i < arr.size(); ++i)
		{
			if (i > 0)
				out.push_back(',');
			out.push_back('{');
			bool first = true;
			for (const auto& [k, v] : arr[i])
			{
				if (!first)
					out.push_back(',');
				first = false;
				out += EscapeString(k);
				out.push_back(':');
				if (v.type == JsonValue::Type::Int)
					out += std::to_string(v.intVal);
				else if (v.type == JsonValue::Type::String)
					out += EscapeString(v.strVal);
				else
					out += "null";
			}
			out.push_back('}');
		}
		out.push_back(']');
		return out;
	}

	template <typename T>
	inline T getValue(const JsonObject& obj, const std::string& key)
	{
		auto it = obj.find(key);
		if (it == obj.end())
			return T{};
		if constexpr (std::is_same_v<T, std::string>)
			return it->second.type == JsonValue::Type::String ? it->second.strVal : std::string{};
		else
			return it->second.type == JsonValue::Type::Int ? static_cast<T>(it->second.intVal) : T{};
	}

	inline void insertValue(JsonObject& obj, const std::string& key, int val)
	{
		JsonValue v;
		v.type = JsonValue::Type::Int;
		v.intVal = val;
		obj[key] = std::move(v);
	}

	inline void insertValue(JsonObject& obj, const std::string& key, int64_t val)
	{
		JsonValue v;
		v.type = JsonValue::Type::Int;
		v.intVal = val;
		obj[key] = std::move(v);
	}

	inline void insertValue(JsonObject& obj, const std::string& key, const std::string& val)
	{
		JsonValue v;
		v.type = JsonValue::Type::String;
		v.strVal = val;
		obj[key] = std::move(v);
	}

	inline void insertValue(JsonObject& obj, const std::string& key, const char* val)
	{
		insertValue(obj, key, std::string(val ? val : ""));
	}
}
