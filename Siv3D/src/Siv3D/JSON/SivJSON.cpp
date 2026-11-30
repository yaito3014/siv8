//-----------------------------------------------
//
//	This file is part of the Siv3D Engine.
//
//	Copyright (c) 2008-2026 Ryo Suzuki
//	Copyright (c) 2016-2026 OpenSiv3D Project
//
//	Licensed under the MIT License.
//
//-----------------------------------------------

# include <charconv>
# include <cmath>
# include <Siv3D/JSON.hpp>
# include <Siv3D/Unicode.hpp>
# include <Siv3D/Demangle.hpp>
# include <Siv3D/Error.hpp>
# include <Siv3D/Error/ParseError.hpp>
# include <Siv3D/FormatData.hpp>
# include <Siv3D/TextFileWriter.hpp>
# include <Siv3D/BinaryFileReader.hpp>
SIV3D_DISABLE_MSVC_WARNINGS_PUSH(26819)
# include <ThirdParty/nlohmann/json.hpp>
SIV3D_DISABLE_MSVC_WARNINGS_POP()

namespace s3d
{
	namespace detail
	{
		struct JSONAccess
		{
			using Value = decltype(JSON::m_value);

			[[nodiscard]]
			static Value& Get(JSON& json) noexcept
			{
				return json.m_value;
			}

			[[nodiscard]]
			static const Value& Get(const JSON& json) noexcept
			{
				return json.m_value;
			}
		};
	}

	namespace
	{
		using detail::JSONAccess;

		using Base = nlohmann::ordered_json;

		enum class Index : size_t { Null, Bool, Int, Uint, Float, String, Array, Object, Binary };

		[[nodiscard]]
		constexpr Index IndexOf(const JSON& json) noexcept
		{
			return static_cast<Index>(JSONAccess::Get(json).index());
		}

		template <class Object>
		[[nodiscard]]
		auto Find(Object& object, const StringView key) noexcept -> decltype(&object.front().value)
		{
			for (auto& member : object)
			{
				if (StringView{ member.key } == key)
				{
					return &member.value;
				}
			}

			return nullptr;
		}

		[[nodiscard]]
		bool IsValidCodePoint(const char32 ch) noexcept
		{
			return ((ch < 0xD800) || ((0xDFFF < ch) && (ch <= 0x10FFFF)));
		}

		[[noreturn]]
		void ThrowInvalidCodePoint()
		{
			throw Error{ "JSON: string contains an invalid code point" };
		}

		[[nodiscard]]
		std::string ToUTF8Checked(const String& s)
		{
			if (not Unicode::ValidateUTF32(std::u32string_view{ s.data(), s.size() }))
			{
				ThrowInvalidCodePoint();
			}

			return s.toUTF8();
		}

		////////////////////////////////////////////////////////////////
		//
		//	Parsing
		//
		////////////////////////////////////////////////////////////////

		[[nodiscard]]
		String ExceptionMessage(const nlohmann::ordered_json::exception& e, const bool hasLines)
		{
			std::string_view message = e.what();

			if (const size_t pos = message.find("] "); pos != std::string_view::npos)
			{
				message.remove_prefix(pos + 2);
			}

			// The text position is reported separately as line and character.
			if (hasLines && message.starts_with("parse error"))
			{
				if (const size_t pos = message.find(": "); pos != std::string_view::npos)
				{
					message.remove_prefix(pos + 2);
				}
			}

			return Unicode::FromUTF8(message);
		}

		/// @param position 1-based byte position of the offending input, or size + 1 at the end of input
		[[nodiscard]]
		JSONParseErrorReason MakeTextReason(const std::string_view input, const size_t position, String message)
		{
			JSONParseErrorReason reason{ .message = std::move(message), .line = 1, .character = 1 };
			const size_t count = Min((position ? (position - 1) : 0), input.size());
			size_t character = 0;

			for (size_t i = 0; i < count; ++i)
			{
				const uint8 ch = static_cast<uint8>(input[i]);

				if (ch == '\n')
				{
					++reason.line;
					character = 0;
				}
				else if ((ch & 0xC0) != 0x80)
				{
					++character;
				}
			}

			reason.character = (character + 1);
			return reason;
		}

		class Builder
		{
		public:

			explicit Builder(const bool hasLines) noexcept
				: m_hasLines{ hasLines } {}

			bool null() { return put(std::monostate{}); }

			bool boolean(const bool value) { return put(value); }

			bool number_integer(const std::int64_t value) { return put(static_cast<int64>(value)); }

			bool number_unsigned(const std::uint64_t value) { return put(static_cast<uint64>(value)); }

			bool number_float(const double value, const std::string&) { return put(value); }

			bool string(std::string& value)
			{
				String s;

				if (not toString(value, s))
				{
					return false;
				}

				return put(std::move(s));
			}

			bool binary(Base::binary_t& value)
			{
				return put(Blob{ value.data(), value.size() });
			}

			bool start_object(std::size_t)
			{
				JSON& target = slot();
				JSONAccess::Get(target).emplace<JSON::object_type>();
				m_stack.push_back(&target);
				return true;
			}

			bool key(std::string& key)
			{
				String k;

				if (not toString(key, k))
				{
					return false;
				}

				auto& object = std::get<JSON::object_type>(JSONAccess::Get(*m_stack.back()));

				// A duplicate key keeps its first position and takes the last value.
				if (JSON* found = Find(object, k))
				{
					m_pendingMember = found;
				}
				else
				{
					m_pendingMember = &object.emplace_back(std::move(k), JSON()).value;
				}

				return true;
			}

			bool end_object()
			{
				m_stack.pop_back();
				return true;
			}

			bool start_array(std::size_t)
			{
				JSON& target = slot();
				JSONAccess::Get(target).emplace<JSON::array_type>();
				m_stack.push_back(&target);
				return true;
			}

			bool end_array()
			{
				m_stack.pop_back();
				return true;
			}

			bool parse_error(const std::size_t position, const std::string&, const nlohmann::ordered_json::exception& e)
			{
				m_errorPosition = position;
				m_errorMessage = ExceptionMessage(e, m_hasLines);
				return false;
			}

			[[nodiscard]]
			JSON& root() noexcept
			{
				return m_root;
			}

			[[nodiscard]]
			JSONParseErrorReason reason(const std::string_view input) &&
			{
				if (m_hasLines)
				{
					return MakeTextReason(input, m_errorPosition, std::move(m_errorMessage));
				}

				return{ .message = std::move(m_errorMessage) };
			}

		private:

			JSON m_root;

			// Each entry points into a container that is not modified until the entry is popped.
			std::vector<JSON*> m_stack;

			JSON* m_pendingMember = nullptr;

			size_t m_errorPosition = 0;

			String m_errorMessage;

			bool m_hasLines = true;

			[[nodiscard]]
			JSON& slot()
			{
				if (m_stack.empty())
				{
					return m_root;
				}

				if (auto* array = std::get_if<JSON::array_type>(&JSONAccess::Get(*m_stack.back())))
				{
					return array->emplace_back();
				}

				return *m_pendingMember;
			}

			template <class Value>
			bool put(Value&& value)
			{
				JSONAccess::Get(slot()) = std::forward<Value>(value);
				return true;
			}

			// The text lexer validates UTF-8, but the binary-format readers do not.
			bool toString(const std::string_view utf8, String& dst)
			{
				Unicode::FromUTF8(utf8, dst);

				if (dst.empty() && (not utf8.empty()))
				{
					m_errorMessage = U"invalid UTF-8 string";
					return false;
				}

				return true;
			}
		};

		[[nodiscard]]
		Result<JSON, JSONParseErrorReason> ParseUTF8(const std::string_view s)
		{
			if (const size_t pos = s.find('\0'); pos != std::string_view::npos)
			{
				return Err{ MakeTextReason(s, (pos + 1), U"unescaped NUL in input") };
			}

			Builder builder{ true };

			if (Base::sax_parse(s, &builder, Base::input_format_t::json, true, true))
			{
				return std::move(builder.root());
			}

			return Err{ std::move(builder).reason(s) };
		}

		[[nodiscard]]
		Result<JSON, JSONParseErrorReason> ParseUTF32(const StringView s)
		{
			if (not Unicode::ValidateUTF32(std::u32string_view{ s.data(), s.size() }))
			{
				return Err{ JSONParseErrorReason{ .message = U"input contains an invalid code point" } };
			}

			return ParseUTF8(Unicode::ToUTF8(s));
		}

		[[nodiscard]]
		JSON ParseBinary(const Blob& data, const Base::input_format_t format, const char32* name)
		{
			const uint8* first = static_cast<const uint8*>(static_cast<const void*>(data.data()));
			Builder builder{ false };

			if (Base::sax_parse(first, (first + data.size()), &builder, format, true))
			{
				return std::move(builder.root());
			}

			throw ParseError{ String{ name } + U": " + std::move(builder).reason({}).message };
		}

		[[nodiscard]]
		Result<JSON, JSONParseErrorReason> ReadJSON(IReader& reader)
		{
			const auto error = [](const char32* message) -> Result<JSON, JSONParseErrorReason>
				{
					return Err{ JSONParseErrorReason{ .message = message } };
				};

			if (not reader.isOpen())
			{
				return error(U"reader is not open");
			}

			const int64 size = (reader.size() - reader.getPos());

			if (size < 0)
			{
				return error(U"invalid reader position");
			}

			const auto buffer = std::make_unique_for_overwrite<char[]>(static_cast<size_t>(size));
			const std::string_view bytes{ buffer.get(), static_cast<size_t>(size) };
			int64 offset = 0;

			while (offset < size)
			{
				const int64 count = reader.read((buffer.get() + offset), (size - offset));

				if ((count <= 0) || ((size - offset) < count))
				{
					return error(U"incomplete read");
				}

				offset += count;
			}

			// Preserve CR and NUL: text-reader normalization can change JSON tokens.
			const bool littleEndian = bytes.starts_with("\xFF\xFE");

			if (littleEndian || bytes.starts_with("\xFE\xFF"))
			{
				if (bytes.size() % 2)
				{
					return error(U"incomplete UTF-16 code unit");
				}

				std::u16string utf16((bytes.size() / 2 - 1), u'\0');

				for (size_t i = 0; i < utf16.size(); ++i)
				{
					const uint16 first = static_cast<uint8>(bytes[2 + i * 2]);
					const uint16 second = static_cast<uint8>(bytes[3 + i * 2]);
					utf16[i] = static_cast<char16>(littleEndian ? (first | (second << 8)) : ((first << 8) | second));
				}

				const std::string utf8 = Unicode::UTF16ToUTF8(utf16);

				if (utf8.empty() && (not utf16.empty()))
				{
					return error(U"invalid UTF-16");
				}

				return ParseUTF8(utf8);
			}

			return ParseUTF8(bytes);
		}

		[[nodiscard]]
		JSON ValueOrThrow(Result<JSON, JSONParseErrorReason>&& result, const char32* name)
		{
			if (not result)
			{
				throw ParseError{ String{ name } + U": " + result.error().format() };
			}

			return std::move(*result);
		}

		////////////////////////////////////////////////////////////////
		//
		//	Formatting
		//
		////////////////////////////////////////////////////////////////

		// Matches nlohmann::json::dump() so that existing output stays byte-identical.
		template <class Out>
		class Writer
		{
		public:

			Writer(Out& out, const bool pretty, const char32 indent, const size_t indentWidth, const EnsureAscii ensureAscii) noexcept
				: m_out{ out }
				, m_indent{ indent }
				, m_indentWidth{ indentWidth }
				, m_pretty{ pretty }
				, m_ensureAscii{ ensureAscii.getBool() } {}

			void write(const JSON& json, const size_t level)
			{
				const auto& value = JSONAccess::Get(json);

				switch (static_cast<Index>(value.index()))
				{
				case Index::Null:
					ascii("null");
					break;
				case Index::Bool:
					ascii(*std::get_if<bool>(&value) ? "true" : "false");
					break;
				case Index::Int:
					integer(*std::get_if<int64>(&value));
					break;
				case Index::Uint:
					integer(*std::get_if<uint64>(&value));
					break;
				case Index::Float:
					floatingPoint(*std::get_if<double>(&value));
					break;
				case Index::String:
					string(*std::get_if<String>(&value));
					break;
				case Index::Array:
					array(*std::get_if<JSON::array_type>(&value), level);
					break;
				case Index::Object:
					object(*std::get_if<JSON::object_type>(&value), level);
					break;
				case Index::Binary:
					binary(*std::get_if<Blob>(&value), level);
					break;
				}
			}

		private:

			Out& m_out;

			char32 m_indent;

			size_t m_indentWidth;

			bool m_pretty;

			bool m_ensureAscii;

			void put(const char ch)
			{
				m_out.push_back(static_cast<typename Out::value_type>(ch));
			}

			void ascii(const std::string_view s)
			{
				if constexpr (std::same_as<Out, std::string>)
				{
					m_out.append(s);
				}
				else
				{
					for (const char ch : s)
					{
						put(ch);
					}
				}
			}

			void codePoint(const char32 ch)
			{
				if constexpr (std::same_as<Out, std::string>)
				{
					if (ch < 0x80)
					{
						put(static_cast<char>(ch));
					}
					else if (ch < 0x800)
					{
						put(static_cast<char>(0xC0 | (ch >> 6)));
						put(static_cast<char>(0x80 | (ch & 0x3F)));
					}
					else if (ch < 0x10000)
					{
						put(static_cast<char>(0xE0 | (ch >> 12)));
						put(static_cast<char>(0x80 | ((ch >> 6) & 0x3F)));
						put(static_cast<char>(0x80 | (ch & 0x3F)));
					}
					else
					{
						put(static_cast<char>(0xF0 | (ch >> 18)));
						put(static_cast<char>(0x80 | ((ch >> 12) & 0x3F)));
						put(static_cast<char>(0x80 | ((ch >> 6) & 0x3F)));
						put(static_cast<char>(0x80 | (ch & 0x3F)));
					}
				}
				else
				{
					m_out.push_back(ch);
				}
			}

			void newLine(const size_t level)
			{
				put('\n');

				for (size_t i = 0; i < (level * m_indentWidth); ++i)
				{
					codePoint(m_indent);
				}
			}

			template <class Int>
			void integer(const Int value)
			{
				char buffer[24];
				ascii({ buffer, std::to_chars(buffer, (buffer + sizeof(buffer)), value).ptr });
			}

			void floatingPoint(double value)
			{
				if (not std::isfinite(value))
				{
					ascii("null");
					return;
				}

				if (std::signbit(value))
				{
					put('-');
					value = -value;
				}

				if (value == 0.0)
				{
					ascii("0.0");
					return;
				}

				// Shortest round-trip digits, laid out with nlohmann's thresholds (kMinExp = -4, kMaxExp = 15).
				char scientific[32];
				const char* const end = std::to_chars(scientific, (scientific + sizeof(scientific)), value, std::chars_format::scientific).ptr;
				char digits[20];
				int32 digitCount = 0;
				const char* p = scientific;
				digits[digitCount++] = *p++;

				if (*p == '.')
				{
					++p;

					while (*p != 'e')
					{
						digits[digitCount++] = *p++;
					}
				}

				++p;
				const bool negativeExponent = (*p == '-');
				++p;
				int32 exponent = 0;
				std::from_chars(p, end, exponent);
				const int32 n = ((negativeExponent ? -exponent : exponent) + 1);
				const std::string_view allDigits{ digits, static_cast<size_t>(digitCount) };

				if ((digitCount <= n) && (n <= 15))
				{
					ascii(allDigits);

					for (int32 i = digitCount; i < n; ++i)
					{
						put('0');
					}

					ascii(".0");
				}
				else if ((0 < n) && (n <= 15))
				{
					ascii(allDigits.substr(0, n));
					put('.');
					ascii(allDigits.substr(n));
				}
				else if ((-4 < n) && (n <= 0))
				{
					ascii("0.");

					for (int32 i = n; i < 0; ++i)
					{
						put('0');
					}

					ascii(allDigits);
				}
				else
				{
					put(digits[0]);

					if (1 < digitCount)
					{
						put('.');
						ascii(allDigits.substr(1));
					}

					int32 e = (n - 1);
					put('e');
					put((e < 0) ? '-' : '+');
					e = ((e < 0) ? -e : e);

					if (e < 10)
					{
						put('0');
						put(static_cast<char>('0' + e));
					}
					else if (e < 100)
					{
						put(static_cast<char>('0' + e / 10));
						put(static_cast<char>('0' + e % 10));
					}
					else
					{
						put(static_cast<char>('0' + e / 100));
						put(static_cast<char>('0' + (e / 10) % 10));
						put(static_cast<char>('0' + e % 10));
					}
				}
			}

			void escape(const uint32 codeUnit)
			{
				constexpr char Hex[] = "0123456789abcdef";
				put('\\');
				put('u');
				put(Hex[(codeUnit >> 12) & 0xF]);
				put(Hex[(codeUnit >> 8) & 0xF]);
				put(Hex[(codeUnit >> 4) & 0xF]);
				put(Hex[codeUnit & 0xF]);
			}

			void string(const String& s)
			{
				put('"');

				for (const char32 ch : s)
				{
					switch (ch)
					{
					case U'"':
						ascii("\\\"");
						break;
					case U'\\':
						ascii("\\\\");
						break;
					case U'\b':
						ascii("\\b");
						break;
					case U'\f':
						ascii("\\f");
						break;
					case U'\n':
						ascii("\\n");
						break;
					case U'\r':
						ascii("\\r");
						break;
					case U'\t':
						ascii("\\t");
						break;
					default:
						if (not IsValidCodePoint(ch))
						{
							ThrowInvalidCodePoint();
						}

						if (ch <= 0x1F)
						{
							escape(ch);
						}
						else if (m_ensureAscii && (0x7F <= ch))
						{
							if (ch <= 0xFFFF)
							{
								escape(ch);
							}
							else
							{
								escape(0xD7C0 + (ch >> 10));
								escape(0xDC00 + (ch & 0x3FF));
							}
						}
						else
						{
							codePoint(ch);
						}
					}
				}

				put('"');
			}

			void array(const JSON::array_type& array, const size_t level)
			{
				if (array.isEmpty())
				{
					ascii("[]");
					return;
				}

				put('[');

				for (size_t i = 0; i < array.size(); ++i)
				{
					if (i)
					{
						put(',');
					}

					if (m_pretty)
					{
						newLine(level + 1);
					}

					write(array[i], (level + 1));
				}

				if (m_pretty)
				{
					newLine(level);
				}

				put(']');
			}

			void object(const JSON::object_type& object, const size_t level)
			{
				if (object.isEmpty())
				{
					ascii("{}");
					return;
				}

				put('{');

				for (size_t i = 0; i < object.size(); ++i)
				{
					if (i)
					{
						put(',');
					}

					if (m_pretty)
					{
						newLine(level + 1);
					}

					string(object[i].key);
					ascii(m_pretty ? ": " : ":");
					write(object[i].value, (level + 1));
				}

				if (m_pretty)
				{
					newLine(level);
				}

				put('}');
			}

			void binary(const Blob& blob, const size_t level)
			{
				put('{');

				if (m_pretty)
				{
					newLine(level + 1);
				}

				ascii(m_pretty ? "\"bytes\": [" : "\"bytes\":[");

				for (size_t i = 0; i < blob.size(); ++i)
				{
					if (i)
					{
						ascii(m_pretty ? ", " : ",");
					}

					integer(static_cast<uint32>(blob[i]));
				}

				put(']');
				put(',');

				if (m_pretty)
				{
					newLine(level + 1);
				}

				ascii(m_pretty ? "\"subtype\": null" : "\"subtype\":null");

				if (m_pretty)
				{
					newLine(level);
				}

				put('}');
			}
		};

		template <class Out>
		[[nodiscard]]
		Out FormatJSON(const JSON& json, const bool pretty, const char32 indent, const size_t indentWidth, const EnsureAscii ensureAscii)
		{
			Out out;
			Writer<Out>{ out, pretty, indent, indentWidth, ensureAscii }.write(json, 0);
			return out;
		}

		[[nodiscard]]
		bool SaveUTF8(const FilePathView path, const std::string& text)
		{
			TextFileWriter writer{ path };

			if (not writer)
			{
				return false;
			}

			writer.writeUTF8(text);
			return true;
		}

		////////////////////////////////////////////////////////////////
		//
		//	nlohmann::ordered_json bridge (binary formats, flatten)
		//
		////////////////////////////////////////////////////////////////

		[[nodiscard]]
		Base ToBase(const JSON& json)
		{
			const auto& value = JSONAccess::Get(json);

			switch (static_cast<Index>(value.index()))
			{
			case Index::Null:
				return nullptr;
			case Index::Bool:
				return *std::get_if<bool>(&value);
			case Index::Int:
				return *std::get_if<int64>(&value);
			case Index::Uint:
				return *std::get_if<uint64>(&value);
			case Index::Float:
				return *std::get_if<double>(&value);
			case Index::String:
				return ToUTF8Checked(*std::get_if<String>(&value));
			case Index::Array:
				{
					Base result = Base::array();
					auto& array = result.get_ref<Base::array_t&>();
					array.reserve(json.size());

					for (const JSON& element : *std::get_if<JSON::array_type>(&value))
					{
						array.push_back(ToBase(element));
					}

					return result;
				}
			case Index::Object:
				{
					Base result = Base::object();
					// Keys are already unique, so skip ordered_map's linear duplicate check.
					auto& members = static_cast<Base::object_t::Container&>(result.get_ref<Base::object_t&>());
					members.reserve(json.size());

					for (const JSONMember& member : *std::get_if<JSON::object_type>(&value))
					{
						members.emplace_back(ToUTF8Checked(member.key), ToBase(member.value));
					}

					return result;
				}
			case Index::Binary:
				{
					const Blob& blob = *std::get_if<Blob>(&value);
					const uint8* first = static_cast<const uint8*>(static_cast<const void*>(blob.data()));
					return Base::binary(std::vector<std::uint8_t>(first, (first + blob.size())));
				}
			}

			return nullptr;
		}

		[[nodiscard]]
		JSON FromBase(const Base& base)
		{
			switch (base.type())
			{
			case Base::value_t::boolean:
				return JSON(base.get<bool>());
			case Base::value_t::number_integer:
				return JSON(base.get<int64>());
			case Base::value_t::number_unsigned:
				return JSON(base.get<uint64>());
			case Base::value_t::number_float:
				return JSON(base.get<double>());
			case Base::value_t::string:
				return JSON(Unicode::FromUTF8(base.get_ref<const std::string&>()));
			case Base::value_t::array:
				{
					JSON result = JSON::EmptyArray();
					auto& array = result.arrayView();
					array.reserve(base.size());

					for (const Base& element : base)
					{
						array.push_back(FromBase(element));
					}

					return result;
				}
			case Base::value_t::object:
				{
					JSON result = JSON::EmptyObject();
					auto& object = result.objectView();
					object.reserve(base.size());

					for (const auto& [key, element] : base.items())
					{
						object.push_back(JSONMember{ Unicode::FromUTF8(key), FromBase(element) });
					}

					return result;
				}
			case Base::value_t::binary:
				{
					const auto& binary = base.get_binary();
					return JSON(Blob{ binary.data(), binary.size() });
				}
			default:
				return JSON();
			}
		}

		template <class Function>
		[[nodiscard]]
		auto CallBase(const char32* name, Function&& function)
		{
			try
			{
				return function();
			}
			catch (const Base::exception& e)
			{
				throw Error{ String{ name } + U": " + ExceptionMessage(e, false) };
			}
		}

		[[nodiscard]]
		Blob ToBlob(const std::vector<std::uint8_t>& bytes)
		{
			return Blob{ bytes.data(), bytes.size() };
		}

		[[noreturn]]
		void ThrowNotAnObject(const char32* function)
		{
			throw Error{ String{ function } + U": This JSON value is not an object" };
		}

		[[noreturn]]
		void ThrowNotAnArray(const char32* function)
		{
			throw Error{ String{ function } + U": This JSON value is not an array" };
		}

		[[noreturn]]
		void ThrowIndexOutOfRange(const char32* function)
		{
			throw Error{ String{ function } + U": Index out of range" };
		}

		[[noreturn]]
		void ThrowKeyNotFound(const StringView key)
		{
			throw Error{ U"JSON::operator [](): key not found: " + String{ key } };
		}
	}

	namespace detail
	{
		void ThrowJSONGetError(const char* typeName, const JSON& json)
		{
			String text;

			try
			{
				text = json.formatMinified();
			}
			catch (const Error&)
			{
				text = U"<invalid string>";
			}

			if (64 < text.size())
			{
				text.resize(64);
				text.append(U"...");
			}

			throw Error{ U"JSON::get<" + Demangle(typeName) + U">(" + text + U") failed" };
		}

		String JSONStringFromUTF8(const std::string_view s)
		{
			String result = Unicode::FromUTF8(s);

			if (result.empty() && (not s.empty()))
			{
				throw Error{ "JSON: string is not valid UTF-8" };
			}

			return result;
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	(constructor)
	//
	////////////////////////////////////////////////////////////////

	JSON::JSON(const JSONValueType valueType)
	{
		switch (valueType)
		{
		case JSONValueType::Null:
			break;
		case JSONValueType::Object:
			m_value.emplace<object_type>();
			break;
		case JSONValueType::Array:
			m_value.emplace<array_type>();
			break;
		case JSONValueType::String:
			m_value.emplace<String>();
			break;
		case JSONValueType::Bool:
			m_value.emplace<bool>(false);
			break;
		case JSONValueType::NumberInt:
			m_value.emplace<int64>(0);
			break;
		case JSONValueType::NumberUint:
			m_value.emplace<uint64>(0);
			break;
		case JSONValueType::NumberFloat:
			m_value.emplace<double>(0.0);
			break;
		case JSONValueType::Binary:
			m_value.emplace<Blob>();
			break;
		}
	}

	JSON::JSON(const std::initializer_list<JSON> init)
	{
		const bool isObject = std::all_of(init.begin(), init.end(), [](const JSON& element)
			{
				const array_type* pair = std::get_if<array_type>(&element.m_value);
				return (pair && (pair->size() == 2) && (*pair)[0].isString());
			});

		if (isObject)
		{
			object_type& object = m_value.emplace<object_type>();
			object.reserve(init.size());

			for (const JSON& element : init)
			{
				const array_type& pair = *std::get_if<array_type>(&element.m_value);
				const String& key = *std::get_if<String>(&pair[0].m_value);

				// Like nlohmann::json, the first occurrence of a duplicate key wins.
				if (not Find(object, key))
				{
					object.push_back(JSONMember{ key, pair[1] });
				}
			}
		}
		else
		{
			m_value.emplace<array_type>(init.begin(), init.end());
		}
	}

	JSON::JSON(JSON&& other) noexcept
		: m_value{ std::move(other.m_value) }
	{
		other.m_value.emplace<std::monostate>();
	}

	////////////////////////////////////////////////////////////////
	//
	//	operator =
	//
	////////////////////////////////////////////////////////////////

	JSON& JSON::operator =(const JSON& other)
	{
		if (this != &other)
		{
			// Copy first: other may be an ancestor or a descendant of *this.
			JSON copy(other);
			m_value = std::move(copy.m_value);
		}

		return *this;
	}

	JSON& JSON::operator =(JSON&& other) noexcept
	{
		if (this != &other)
		{
			// Detach first: other may be a descendant of *this, destroyed by the assignment.
			auto value = std::move(other.m_value);
			other.m_value.emplace<std::monostate>();
			m_value = std::move(value);
		}

		return *this;
	}

	////////////////////////////////////////////////////////////////
	//
	//	getType
	//
	////////////////////////////////////////////////////////////////

	JSONValueType JSON::getType() const noexcept
	{
		switch (IndexOf(*this))
		{
		case Index::Bool:
			return JSONValueType::Bool;
		case Index::Int:
			return JSONValueType::NumberInt;
		case Index::Uint:
			return JSONValueType::NumberUint;
		case Index::Float:
			return JSONValueType::NumberFloat;
		case Index::String:
			return JSONValueType::String;
		case Index::Array:
			return JSONValueType::Array;
		case Index::Object:
			return JSONValueType::Object;
		case Index::Binary:
			return JSONValueType::Binary;
		default:
			return JSONValueType::Null;
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	isNull, isBool, isNumber, isInt, isUint, isFloat, isString, isPrimitive, isArray, isObject, isBinary
	//
	////////////////////////////////////////////////////////////////

	bool JSON::isNull() const noexcept
	{
		return (IndexOf(*this) == Index::Null);
	}

	bool JSON::isBool() const noexcept
	{
		return (IndexOf(*this) == Index::Bool);
	}

	bool JSON::isNumber() const noexcept
	{
		const Index index = IndexOf(*this);
		return ((index == Index::Int) || (index == Index::Uint) || (index == Index::Float));
	}

	bool JSON::isInt() const noexcept
	{
		const Index index = IndexOf(*this);
		return ((index == Index::Int) || (index == Index::Uint));
	}

	bool JSON::isUint() const noexcept
	{
		return (IndexOf(*this) == Index::Uint);
	}

	bool JSON::isFloat() const noexcept
	{
		return (IndexOf(*this) == Index::Float);
	}

	bool JSON::isString() const noexcept
	{
		return (IndexOf(*this) == Index::String);
	}

	bool JSON::isPrimitive() const noexcept
	{
		const Index index = IndexOf(*this);
		return ((index != Index::Array) && (index != Index::Object));
	}

	bool JSON::isArray() const noexcept
	{
		return (IndexOf(*this) == Index::Array);
	}

	bool JSON::isObject() const noexcept
	{
		return (IndexOf(*this) == Index::Object);
	}

	bool JSON::isBinary() const noexcept
	{
		return (IndexOf(*this) == Index::Binary);
	}

	////////////////////////////////////////////////////////////////
	//
	//	operator bool
	//
	////////////////////////////////////////////////////////////////

	JSON::operator bool() const noexcept
	{
		return (not isNull());
	}

	////////////////////////////////////////////////////////////////
	//
	//	hasElement, contains
	//
	////////////////////////////////////////////////////////////////

	bool JSON::hasElement(const std::string_view key) const
	{
		return hasElement(detail::JSONStringFromUTF8(key));
	}

	bool JSON::hasElement(const StringView key) const noexcept
	{
		const object_type* object = std::get_if<object_type>(&m_value);
		return (object && Find(*object, key));
	}

	bool JSON::contains(const std::string_view key) const
	{
		return hasElement(key);
	}

	bool JSON::contains(const StringView key) const noexcept
	{
		return hasElement(key);
	}

	////////////////////////////////////////////////////////////////
	//
	//	size
	//
	////////////////////////////////////////////////////////////////

	size_t JSON::size() const noexcept
	{
		if (const array_type* array = std::get_if<array_type>(&m_value))
		{
			return array->size();
		}

		if (const object_type* object = std::get_if<object_type>(&m_value))
		{
			return object->size();
		}

		return (isNull() ? 0 : 1);
	}

	////////////////////////////////////////////////////////////////
	//
	//	getString, getUTF8, getBinary
	//
	////////////////////////////////////////////////////////////////

	const String& JSON::getString() const&
	{
		if (const String* s = std::get_if<String>(&m_value))
		{
			return *s;
		}

		throw Error{ "JSON::getString(): This JSON value is not a string" };
	}

	String JSON::getString() &&
	{
		if (String* s = std::get_if<String>(&m_value))
		{
			return std::move(*s);
		}

		throw Error{ "JSON::getString(): This JSON value is not a string" };
	}

	std::string JSON::getUTF8() const
	{
		if (const String* s = std::get_if<String>(&m_value))
		{
			return ToUTF8Checked(*s);
		}

		throw Error{ "JSON::getUTF8(): This JSON value is not a string" };
	}

	const Blob& JSON::getBinary() const&
	{
		if (const Blob* blob = std::get_if<Blob>(&m_value))
		{
			return *blob;
		}

		throw Error{ "JSON::getBinary(): This JSON value is not a binary" };
	}

	Blob JSON::getBinary() &&
	{
		if (Blob* blob = std::get_if<Blob>(&m_value))
		{
			return std::move(*blob);
		}

		throw Error{ "JSON::getBinary(): This JSON value is not a binary" };
	}

	////////////////////////////////////////////////////////////////
	//
	//	operator []
	//
	////////////////////////////////////////////////////////////////

	JSON& JSON::operator [](const std::string_view key) &
	{
		return operator [](StringView{ detail::JSONStringFromUTF8(key) });
	}

	const JSON& JSON::operator [](const std::string_view key) const&
	{
		return operator [](StringView{ detail::JSONStringFromUTF8(key) });
	}

	JSON JSON::operator [](const std::string_view key) &&
	{
		return std::move(*this)[StringView{ detail::JSONStringFromUTF8(key) }];
	}

	JSON& JSON::operator [](const StringView key) &
	{
		if (isNull())
		{
			m_value.emplace<object_type>();
		}

		object_type* object = std::get_if<object_type>(&m_value);

		if (not object)
		{
			ThrowNotAnObject(U"JSON::operator [](StringView)");
		}

		if (JSON* found = Find(*object, key))
		{
			return *found;
		}

		return object->emplace_back(String{ key }, JSON()).value;
	}

	const JSON& JSON::operator [](const StringView key) const&
	{
		const object_type* object = std::get_if<object_type>(&m_value);

		if (not object)
		{
			ThrowNotAnObject(U"JSON::operator [](StringView)");
		}

		if (const JSON* found = Find(*object, key))
		{
			return *found;
		}

		ThrowKeyNotFound(key);
	}

	JSON JSON::operator [](const StringView key) &&
	{
		if (isNull())
		{
			return JSON();
		}

		object_type* object = std::get_if<object_type>(&m_value);

		if (not object)
		{
			ThrowNotAnObject(U"JSON::operator [](StringView)");
		}

		if (JSON* found = Find(*object, key))
		{
			return std::move(*found);
		}

		return JSON();
	}

	JSON& JSON::operator [](const size_t index) &
	{
		array_type* array = std::get_if<array_type>(&m_value);

		if (not array)
		{
			ThrowNotAnArray(U"JSON::operator [](size_t)");
		}

		if (array->size() <= index)
		{
			ThrowIndexOutOfRange(U"JSON::operator [](size_t)");
		}

		return (*array)[index];
	}

	const JSON& JSON::operator [](const size_t index) const&
	{
		const array_type* array = std::get_if<array_type>(&m_value);

		if (not array)
		{
			ThrowNotAnArray(U"JSON::operator [](size_t)");
		}

		if (array->size() <= index)
		{
			ThrowIndexOutOfRange(U"JSON::operator [](size_t)");
		}

		return (*array)[index];
	}

	JSON JSON::operator [](const size_t index) &&
	{
		return std::move(operator [](index));
	}

	////////////////////////////////////////////////////////////////
	//
	//	arrayView, objectView
	//
	////////////////////////////////////////////////////////////////

	JSON::array_type& JSON::arrayView()
	{
		if (array_type* array = std::get_if<array_type>(&m_value))
		{
			return *array;
		}

		ThrowNotAnArray(U"JSON::arrayView()");
	}

	const JSON::array_type& JSON::arrayView() const
	{
		if (const array_type* array = std::get_if<array_type>(&m_value))
		{
			return *array;
		}

		ThrowNotAnArray(U"JSON::arrayView()");
	}

	JSON::object_type& JSON::objectView()
	{
		if (object_type* object = std::get_if<object_type>(&m_value))
		{
			return *object;
		}

		ThrowNotAnObject(U"JSON::objectView()");
	}

	const JSON::object_type& JSON::objectView() const
	{
		if (const object_type* object = std::get_if<object_type>(&m_value))
		{
			return *object;
		}

		ThrowNotAnObject(U"JSON::objectView()");
	}

	////////////////////////////////////////////////////////////////
	//
	//	push_back, pop_back
	//
	////////////////////////////////////////////////////////////////

	void JSON::push_back(JSON value)
	{
		if (isNull())
		{
			m_value.emplace<array_type>();
		}

		array_type* array = std::get_if<array_type>(&m_value);

		if (not array)
		{
			ThrowNotAnArray(U"JSON::push_back()");
		}

		array->push_back(std::move(value));
	}

	void JSON::pop_back()
	{
		array_type* array = std::get_if<array_type>(&m_value);

		if (not array)
		{
			ThrowNotAnArray(U"JSON::pop_back()");
		}

		if (array->isEmpty())
		{
			throw Error{ "JSON::pop_back(): The array is empty" };
		}

		array->pop_back();
	}

	////////////////////////////////////////////////////////////////
	//
	//	clear
	//
	////////////////////////////////////////////////////////////////

	void JSON::clear() noexcept
	{
		std::visit([](auto& value)
			{
				using Type = std::remove_cvref_t<decltype(value)>;

				if constexpr (std::same_as<Type, std::monostate>)
				{
					return;
				}
				else if constexpr (std::is_arithmetic_v<Type>)
				{
					value = Type{};
				}
				else
				{
					value.clear();
				}
			}, m_value);
	}

	////////////////////////////////////////////////////////////////
	//
	//	erase
	//
	////////////////////////////////////////////////////////////////

	void JSON::erase(const std::string_view key)
	{
		erase(StringView{ detail::JSONStringFromUTF8(key) });
	}

	void JSON::erase(const StringView key)
	{
		if (object_type* object = std::get_if<object_type>(&m_value))
		{
			for (auto it = object->begin(); it != object->end(); ++it)
			{
				if (StringView{ it->key } == key)
				{
					object->erase(it);
					return;
				}
			}
		}
	}

	void JSON::erase(const size_t index)
	{
		array_type* array = std::get_if<array_type>(&m_value);

		if (not array)
		{
			ThrowNotAnArray(U"JSON::erase(size_t)");
		}

		if (array->size() <= index)
		{
			ThrowIndexOutOfRange(U"JSON::erase(size_t)");
		}

		array->erase(array->begin() + index);
	}

	////////////////////////////////////////////////////////////////
	//
	//	begin, end, cbegin, cend
	//
	////////////////////////////////////////////////////////////////

	JSON::iterator JSON::begin()
	{
		return objectView().begin();
	}

	JSON::iterator JSON::end()
	{
		return objectView().end();
	}

	JSON::const_iterator JSON::begin() const
	{
		return objectView().begin();
	}

	JSON::const_iterator JSON::end() const
	{
		return objectView().end();
	}

	JSON::const_iterator JSON::cbegin() const
	{
		return objectView().begin();
	}

	JSON::const_iterator JSON::cend() const
	{
		return objectView().end();
	}

	////////////////////////////////////////////////////////////////
	//
	//	flatten, unflatten
	//
	////////////////////////////////////////////////////////////////

	JSON JSON::flatten() const
	{
		return FromBase(CallBase(U"JSON::flatten()", [this] { return ToBase(*this).flatten(); }));
	}

	JSON JSON::unflatten() const
	{
		return FromBase(CallBase(U"JSON::unflatten()", [this] { return ToBase(*this).unflatten(); }));
	}

	////////////////////////////////////////////////////////////////
	//
	//	format, formatUTF8, formatMinified, formatUTF8Minified
	//
	////////////////////////////////////////////////////////////////

	String JSON::format(const char32 indent, const size_t spaceCount, const EnsureAscii ensureAscii) const
	{
		return FormatJSON<String>(*this, true, indent, spaceCount, ensureAscii);
	}

	std::string JSON::formatUTF8(const char32 indent, const size_t spaceCount, const EnsureAscii ensureAscii) const
	{
		return FormatJSON<std::string>(*this, true, indent, spaceCount, ensureAscii);
	}

	String JSON::formatMinified(const EnsureAscii ensureAscii) const
	{
		return FormatJSON<String>(*this, false, U' ', 0, ensureAscii);
	}

	std::string JSON::formatUTF8Minified(const EnsureAscii ensureAscii) const
	{
		return FormatJSON<std::string>(*this, false, U' ', 0, ensureAscii);
	}

	////////////////////////////////////////////////////////////////
	//
	//	save, saveMinified
	//
	////////////////////////////////////////////////////////////////

	bool JSON::save(const FilePathView path, const char32 indent, const size_t spaceCount, const EnsureAscii ensureAscii) const
	{
		return SaveUTF8(path, formatUTF8(indent, spaceCount, ensureAscii));
	}

	bool JSON::saveMinified(const FilePathView path, const EnsureAscii ensureAscii) const
	{
		return SaveUTF8(path, formatUTF8Minified(ensureAscii));
	}

	////////////////////////////////////////////////////////////////
	//
	//	toBSON, toCBOR, toMessagePack
	//
	////////////////////////////////////////////////////////////////

	Blob JSON::toBSON() const
	{
		return ToBlob(CallBase(U"JSON::toBSON()", [this] { return Base::to_bson(ToBase(*this)); }));
	}

	Blob JSON::toCBOR() const
	{
		return ToBlob(CallBase(U"JSON::toCBOR()", [this] { return Base::to_cbor(ToBase(*this)); }));
	}

	Blob JSON::toMessagePack() const
	{
		return ToBlob(CallBase(U"JSON::toMessagePack()", [this] { return Base::to_msgpack(ToBase(*this)); }));
	}

	////////////////////////////////////////////////////////////////
	//
	//	swap
	//
	////////////////////////////////////////////////////////////////

	void JSON::swap(JSON& other) noexcept
	{
		m_value.swap(other.m_value);
	}

	////////////////////////////////////////////////////////////////
	//
	//	operator ==
	//
	////////////////////////////////////////////////////////////////

	bool operator ==(const JSON& lhs, const JSON& rhs) noexcept
	{
		const auto& l = lhs.m_value;
		const auto& r = rhs.m_value;

		if (l.index() == r.index())
		{
			return (l == r);
		}

		// Numbers compare by value across representations.
		const auto compare = [](const auto& a, const auto& b) -> Optional<bool>
			{
				using A = std::remove_cvref_t<decltype(a)>;
				using B = std::remove_cvref_t<decltype(b)>;

				if constexpr (std::same_as<A, int64> && std::same_as<B, uint64>)
				{
					return ((0 <= a) && (static_cast<uint64>(a) == b));
				}
				else if constexpr (std::same_as<A, uint64> && std::same_as<B, int64>)
				{
					return ((0 <= b) && (a == static_cast<uint64>(b)));
				}
				else if constexpr ((std::same_as<A, int64> || std::same_as<A, uint64>) && std::same_as<B, double>)
				{
					return (static_cast<double>(a) == b);
				}
				else if constexpr (std::same_as<A, double> && (std::same_as<B, int64> || std::same_as<B, uint64>))
				{
					return (a == static_cast<double>(b));
				}
				else
				{
					return none;
				}
			};

		return std::visit(compare, l, r).value_or(false);
	}

	////////////////////////////////////////////////////////////////
	//
	//	Load, LoadResult
	//
	////////////////////////////////////////////////////////////////

	JSON JSON::Load(const FilePathView path)
	{
		return ValueOrThrow(LoadResult(path), U"JSON::Load()");
	}

	JSON JSON::Load(std::unique_ptr<IReader> reader)
	{
		return ValueOrThrow(LoadResult(std::move(reader)), U"JSON::Load()");
	}

	Result<JSON, JSONParseErrorReason> JSON::LoadResult(const FilePathView path)
	{
		BinaryFileReader reader{ path };
		return ReadJSON(reader);
	}

	Result<JSON, JSONParseErrorReason> JSON::LoadResult(std::unique_ptr<IReader> reader)
	{
		if (not reader)
		{
			return Err{ JSONParseErrorReason{ .message = U"null reader" } };
		}

		return ReadJSON(*reader);
	}

	////////////////////////////////////////////////////////////////
	//
	//	Parse, ParseResult
	//
	////////////////////////////////////////////////////////////////

	JSON JSON::Parse(const std::string_view s)
	{
		return ValueOrThrow(ParseUTF8(s), U"JSON::Parse()");
	}

	JSON JSON::Parse(const StringView s)
	{
		return ValueOrThrow(ParseUTF32(s), U"JSON::Parse()");
	}

	Result<JSON, JSONParseErrorReason> JSON::ParseResult(const std::string_view s)
	{
		return ParseUTF8(s);
	}

	Result<JSON, JSONParseErrorReason> JSON::ParseResult(const StringView s)
	{
		return ParseUTF32(s);
	}

	////////////////////////////////////////////////////////////////
	//
	//	FromBSON, FromCBOR, FromMessagePack
	//
	////////////////////////////////////////////////////////////////

	JSON JSON::FromBSON(const Blob& bson)
	{
		return ParseBinary(bson, Base::input_format_t::bson, U"JSON::FromBSON()");
	}

	JSON JSON::FromCBOR(const Blob& cbor)
	{
		return ParseBinary(cbor, Base::input_format_t::cbor, U"JSON::FromCBOR()");
	}

	JSON JSON::FromMessagePack(const Blob& msgpack)
	{
		return ParseBinary(msgpack, Base::input_format_t::msgpack, U"JSON::FromMessagePack()");
	}

	////////////////////////////////////////////////////////////////
	//
	//	EmptyArray, EmptyObject, EmptyBinary
	//
	////////////////////////////////////////////////////////////////

	JSON JSON::EmptyArray()
	{
		return JSON(JSONValueType::Array);
	}

	JSON JSON::EmptyObject()
	{
		return JSON(JSONValueType::Object);
	}

	JSON JSON::EmptyBinary()
	{
		return JSON(JSONValueType::Binary);
	}

	////////////////////////////////////////////////////////////////
	//
	//	Formatter
	//
	////////////////////////////////////////////////////////////////

	void Formatter(FormatData& formatData, const JSON& value)
	{
		formatData.string.append(value.format());
	}

	inline namespace Literals
	{
		inline namespace JSONLiterals
		{
			JSON operator ""_json(const char* str, const size_t length)
			{
				return JSON::Parse(std::string_view{ str, length });
			}

			JSON operator ""_json(const char32_t* str, const size_t length)
			{
				return JSON::Parse(StringView{ str, length });
			}
		}
	}
}
