#pragma once

// 只依赖标准库：这样解析器可以脱离游戏环境单独编译测试。
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace FractureLab::Json
{
	// 极简 JSON 解析：只覆盖本项目 schema 需要的东西（对象/数组/字符串/数字/布尔/null）。
	// 不引第三方库，避免给构建加依赖。
	class Value
	{
	public:
		enum class Type
		{
			kNull,
			kBool,
			kNumber,
			kString,
			kArray,
			kObject
		};

		Type                                      type{ Type::kNull };
		bool                                      boolean{ false };
		double                                    number{ 0.0 };
		std::string                               text;
		std::vector<Value>                        items;
		std::unordered_map<std::string, Value>    members;

		[[nodiscard]] const Value* Find(std::string_view a_key) const;
		[[nodiscard]] std::string  GetString(std::string_view a_key, std::string a_default = {}) const;
		[[nodiscard]] double       GetNumber(std::string_view a_key, double a_default = 0.0) const;
		[[nodiscard]] int          GetInt(std::string_view a_key, int a_default = 0) const;
		[[nodiscard]] bool         GetBool(std::string_view a_key, bool a_default = false) const;
	};

	[[nodiscard]] std::optional<Value> Parse(std::string_view a_text);
}
