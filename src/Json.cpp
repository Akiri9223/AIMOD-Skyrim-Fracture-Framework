#include "Json.h"

namespace FractureLab::Json
{
	namespace
	{
		class Parser
		{
		public:
			explicit Parser(std::string_view a_text) :
				_text(a_text)
			{}

			std::optional<Value> ParseDocument()
			{
				SkipWhitespace();
				auto value = ParseValue(0);
				if (!value) {
					return std::nullopt;
				}
				SkipWhitespace();
				return value;
			}

		private:
			static constexpr int kMaxDepth = 32;

			void SkipWhitespace()
			{
				while (_pos < _text.size()) {
					const char c = _text[_pos];
					if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
						++_pos;
					} else {
						break;
					}
				}
			}

			bool Consume(char a_expected)
			{
				if (_pos < _text.size() && _text[_pos] == a_expected) {
					++_pos;
					return true;
				}
				return false;
			}

			std::optional<Value> ParseValue(int a_depth)
			{
				if (a_depth > kMaxDepth) {
					return std::nullopt;
				}
				if (_pos >= _text.size()) {
					return std::nullopt;
				}

				switch (_text[_pos]) {
				case '{':
					return ParseObject(a_depth);
				case '[':
					return ParseArray(a_depth);
				case '"':
					{
						auto str = ParseString();
						if (!str) {
							return std::nullopt;
						}
						Value value;
						value.type = Value::Type::kString;
						value.text = std::move(*str);
						return value;
					}
				case 't':
					if (_text.substr(_pos, 4) == "true") {
						_pos += 4;
						Value value;
						value.type = Value::Type::kBool;
						value.boolean = true;
						return value;
					}
					return std::nullopt;
				case 'f':
					if (_text.substr(_pos, 5) == "false") {
						_pos += 5;
						Value value;
						value.type = Value::Type::kBool;
						value.boolean = false;
						return value;
					}
					return std::nullopt;
				case 'n':
					if (_text.substr(_pos, 4) == "null") {
						_pos += 4;
						return Value{};
					}
					return std::nullopt;
				default:
					return ParseNumber();
				}
			}

			std::optional<Value> ParseObject(int a_depth)
			{
				if (!Consume('{')) {
					return std::nullopt;
				}
				Value value;
				value.type = Value::Type::kObject;

				SkipWhitespace();
				if (Consume('}')) {
					return value;
				}

				while (true) {
					SkipWhitespace();
					auto key = ParseString();
					if (!key) {
						return std::nullopt;
					}
					SkipWhitespace();
					if (!Consume(':')) {
						return std::nullopt;
					}
					SkipWhitespace();
					auto member = ParseValue(a_depth + 1);
					if (!member) {
						return std::nullopt;
					}
					value.members.emplace(std::move(*key), std::move(*member));

					SkipWhitespace();
					if (Consume(',')) {
						continue;
					}
					if (Consume('}')) {
						return value;
					}
					return std::nullopt;
				}
			}

			std::optional<Value> ParseArray(int a_depth)
			{
				if (!Consume('[')) {
					return std::nullopt;
				}
				Value value;
				value.type = Value::Type::kArray;

				SkipWhitespace();
				if (Consume(']')) {
					return value;
				}

				while (true) {
					SkipWhitespace();
					auto item = ParseValue(a_depth + 1);
					if (!item) {
						return std::nullopt;
					}
					value.items.push_back(std::move(*item));

					SkipWhitespace();
					if (Consume(',')) {
						continue;
					}
					if (Consume(']')) {
						return value;
					}
					return std::nullopt;
				}
			}

			std::optional<std::string> ParseString()
			{
				if (!Consume('"')) {
					return std::nullopt;
				}
				std::string out;
				while (_pos < _text.size()) {
					const char c = _text[_pos++];
					if (c == '"') {
						return out;
					}
					if (c != '\\') {
						out.push_back(c);
						continue;
					}
					if (_pos >= _text.size()) {
						return std::nullopt;
					}
					const char esc = _text[_pos++];
					switch (esc) {
					case '"':
					case '\\':
					case '/':
						out.push_back(esc);
						break;
					case 'n':
						out.push_back('\n');
						break;
					case 't':
						out.push_back('\t');
						break;
					case 'r':
						out.push_back('\r');
						break;
					case 'b':
						out.push_back('\b');
						break;
					case 'f':
						out.push_back('\f');
						break;
					case 'u':
						// \uXXXX：本项目的 JSON 里不会出现，跳过 4 位十六进制
						if (_pos + 4 > _text.size()) {
							return std::nullopt;
						}
						_pos += 4;
						out.push_back('?');
						break;
					default:
						out.push_back(esc);
						break;
					}
				}
				return std::nullopt;
			}

			std::optional<Value> ParseNumber()
			{
				const std::size_t start = _pos;
				if (_pos < _text.size() && (_text[_pos] == '-' || _text[_pos] == '+')) {
					++_pos;
				}
				bool any = false;
				while (_pos < _text.size()) {
					const char c = _text[_pos];
					if ((c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '-' || c == '+') {
						++_pos;
						any = true;
					} else {
						break;
					}
				}
				if (!any) {
					return std::nullopt;
				}

				try {
					Value value;
					value.type = Value::Type::kNumber;
					value.number = std::stod(std::string(_text.substr(start, _pos - start)));
					return value;
				} catch (...) {
					return std::nullopt;
				}
			}

			std::string_view _text;
			std::size_t      _pos{ 0 };
		};
	}

	const Value* Value::Find(std::string_view a_key) const
	{
		if (type != Type::kObject) {
			return nullptr;
		}
		const auto it = members.find(std::string(a_key));
		return it != members.end() ? std::addressof(it->second) : nullptr;
	}

	std::string Value::GetString(std::string_view a_key, std::string a_default) const
	{
		const auto* value = Find(a_key);
		if (!value || value->type != Type::kString) {
			return a_default;
		}
		return value->text;
	}

	double Value::GetNumber(std::string_view a_key, double a_default) const
	{
		const auto* value = Find(a_key);
		if (!value || value->type != Type::kNumber) {
			return a_default;
		}
		return value->number;
	}

	int Value::GetInt(std::string_view a_key, int a_default) const
	{
		const auto* value = Find(a_key);
		if (!value || value->type != Type::kNumber) {
			return a_default;
		}
		return static_cast<int>(value->number);
	}

	bool Value::GetBool(std::string_view a_key, bool a_default) const
	{
		const auto* value = Find(a_key);
		if (!value || value->type != Type::kBool) {
			return a_default;
		}
		return value->boolean;
	}

	std::optional<Value> Parse(std::string_view a_text)
	{
		Parser parser(a_text);
		return parser.ParseDocument();
	}
}
