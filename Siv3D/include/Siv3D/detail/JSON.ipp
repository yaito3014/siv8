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

# pragma once

namespace s3d
{
	namespace detail
	{
		[[noreturn]]
		void ThrowJSONGetError(const char* typeName, const JSON& json);

		[[nodiscard]]
		String JSONStringFromUTF8(std::string_view s);

		template <class Int>
		using JSONIntegerStorage = std::conditional_t<std::is_signed_v<Int>, int64, uint64>;
	}

	////////////////////////////////////////////////////////////////
	//
	//	(constructor)
	//
	////////////////////////////////////////////////////////////////

	inline JSON::JSON(std::nullptr_t) noexcept {}

	template <class Bool>
		requires std::same_as<Bool, bool>
	JSON::JSON(const Bool value) noexcept
		: m_value{ std::in_place_type<bool>, value } {}

	template <Concept::Integral Int>
		requires (not std::same_as<Int, bool>)
	JSON::JSON(const Int value) noexcept
		: m_value{ std::in_place_type<detail::JSONIntegerStorage<Int>>, value } {}

	template <Concept::FloatingPoint Float>
	JSON::JSON(const Float value) noexcept
		: m_value{ std::in_place_type<double>, static_cast<double>(value) } {}

	template <Concept::Enum Enum>
		requires (not std::same_as<Enum, JSONValueType>)
	JSON::JSON(const Enum value) noexcept
		: JSON(static_cast<std::underlying_type_t<Enum>>(value)) {}

	inline JSON::JSON(String&& value) noexcept
		: m_value{ std::in_place_type<String>, std::move(value) } {}

	template <detail::JSONUTF32String StringLike>
	JSON::JSON(const StringLike& value)
		: m_value{ std::in_place_type<String>, StringView{ value } } {}

	template <detail::JSONUTF8String UTF8StringLike>
	JSON::JSON(const UTF8StringLike& value)
		: m_value{ std::in_place_type<String>, detail::JSONStringFromUTF8(std::string_view{ value }) } {}

	inline JSON::JSON(Blob value) noexcept
		: m_value{ std::in_place_type<Blob>, std::move(value) } {}

	template <std::input_iterator Iterator, std::sentinel_for<Iterator> Sentinel>
	JSON::JSON(Iterator first, const Sentinel last)
		: m_value{ std::in_place_type<array_type> }
	{
		array_type& array = std::get<array_type>(m_value);

		for (; first != last; ++first)
		{
			array.emplace_back(*first);
		}
	}

	template <class Type>
		requires detail::JSONHasToJSON<Type>
	JSON::JSON(const Type& value)
		: JSON(JSONSerializer<Type>::ToJSON(value)) {}

	////////////////////////////////////////////////////////////////
	//
	//	get
	//
	////////////////////////////////////////////////////////////////

	template <class Type>
	Type JSON::get() const
	{
		if constexpr (detail::JSONBuiltinValue<Type>)
		{
			if (auto value = getBuiltinOpt<Type>())
			{
				return *std::move(value);
			}

			detail::ThrowJSONGetError(typeid(Type).name(), *this);
		}
		else if constexpr (detail::JSONHasFromJSON<Type>)
		{
			return JSONSerializer<Type>::FromJSON(*this);
		}
		else if constexpr (detail::JSONHasFromJSONOpt<Type>)
		{
			if (auto value = JSONSerializer<Type>::FromJSONOpt(*this))
			{
				return *std::move(value);
			}

			detail::ThrowJSONGetError(typeid(Type).name(), *this);
		}
		else
		{
			static_assert(detail::JSONHasFromJSONOpt<Type>, "JSON::get<Type>(): JSONSerializer<Type> must define FromJSONOpt() or FromJSON()");
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	getOr
	//
	////////////////////////////////////////////////////////////////

	template <class Type, class U>
	Type JSON::getOr(U&& defaultValue) const
	{
		if (auto value = getOpt<Type>())
		{
			return *std::move(value);
		}

		return static_cast<Type>(std::forward<U>(defaultValue));
	}

	////////////////////////////////////////////////////////////////
	//
	//	getOpt
	//
	////////////////////////////////////////////////////////////////

	template <class Type>
	Optional<Type> JSON::getOpt() const
	{
		if constexpr (detail::JSONBuiltinValue<Type>)
		{
			return getBuiltinOpt<Type>();
		}
		else if constexpr (detail::JSONHasFromJSONOpt<Type>)
		{
			return JSONSerializer<Type>::FromJSONOpt(*this);
		}
		else if constexpr (detail::JSONHasFromJSON<Type>)
		{
			try
			{
				return JSONSerializer<Type>::FromJSON(*this);
			}
			catch (const Error&)
			{
				return none;
			}
		}
		else
		{
			static_assert(detail::JSONHasFromJSONOpt<Type>, "JSON::getOpt<Type>(): JSONSerializer<Type> must define FromJSONOpt() or FromJSON()");
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	Load
	//
	////////////////////////////////////////////////////////////////

	template <ReaderObject Reader>
	JSON JSON::Load(Reader&& reader)
	{
		return Load(std::make_unique<Reader>(std::move(reader)));
	}

	////////////////////////////////////////////////////////////////
	//
	//	LoadResult
	//
	////////////////////////////////////////////////////////////////

	template <ReaderObject Reader>
	Result<JSON, JSONParseErrorReason> JSON::LoadResult(Reader&& reader)
	{
		return LoadResult(std::make_unique<Reader>(std::move(reader)));
	}

	////////////////////////////////////////////////////////////////
	//
	//	(private function)
	//
	////////////////////////////////////////////////////////////////

	template <class Type>
	Optional<Type> JSON::getBuiltinOpt() const
	{
		if constexpr (std::same_as<Type, JSON>)
		{
			return *this;
		}
		else if constexpr (std::same_as<Type, bool>)
		{
			if (const bool* p = std::get_if<bool>(&m_value))
			{
				return *p;
			}
		}
		else if constexpr (Concept::Enum<Type>)
		{
			if (const auto value = getBuiltinOpt<std::underlying_type_t<Type>>())
			{
				return static_cast<Type>(*value);
			}
		}
		else if constexpr (Concept::Arithmetic<Type>)
		{
			switch (m_value.index())
			{
			case 1:
				return static_cast<Type>(*std::get_if<1>(&m_value));
			case 2:
				return static_cast<Type>(*std::get_if<2>(&m_value));
			case 3:
				return static_cast<Type>(*std::get_if<3>(&m_value));
			case 4:
				return static_cast<Type>(*std::get_if<4>(&m_value));
			default:
				break;
			}
		}
		else if constexpr (std::same_as<Type, String>)
		{
			if (const String* p = std::get_if<String>(&m_value))
			{
				return *p;
			}
		}
		else if constexpr (std::same_as<Type, std::u32string>)
		{
			if (const String* p = std::get_if<String>(&m_value))
			{
				return std::u32string{ p->data(), p->size() };
			}
		}
		else if constexpr (std::same_as<Type, std::string>)
		{
			if (const String* p = std::get_if<String>(&m_value))
			{
				return p->toUTF8();
			}
		}
		else if constexpr (std::same_as<Type, Blob>)
		{
			if (const Blob* p = std::get_if<Blob>(&m_value))
			{
				return *p;
			}
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	ToJSON
	//
	////////////////////////////////////////////////////////////////

	template <class Type>
		requires std::constructible_from<JSON, const Type&>
	JSON ToJSON(const Type& value)
	{
		return JSON(value);
	}

	////////////////////////////////////////////////////////////////
	//
	//	FromJSON
	//
	////////////////////////////////////////////////////////////////

	template <class Type>
	Type FromJSON(const JSON& json)
	{
		return json.get<Type>();
	}

	////////////////////////////////////////////////////////////////
	//
	//	FromJSONOr
	//
	////////////////////////////////////////////////////////////////

	template <class Type>
		requires (not std::is_reference_v<Type>)
	Type FromJSONOr(const JSON& json, Type&& defaultValue)
	{
		return json.getOr<Type>(std::move(defaultValue));
	}

	template <class Type>
	Type FromJSONOr(const JSON& json, const Type& defaultValue)
	{
		return json.getOr<Type>(defaultValue);
	}

	////////////////////////////////////////////////////////////////
	//
	//	FromJSONOpt
	//
	////////////////////////////////////////////////////////////////

	template <class Type>
	Optional<Type> FromJSONOpt(const JSON& json)
	{
		return json.getOpt<Type>();
	}

	////////////////////////////////////////////////////////////////
	//
	//	JSONSerializer (containers)
	//
	////////////////////////////////////////////////////////////////

	namespace detail
	{
		template <class Range>
		[[nodiscard]]
		JSON JSONArrayFromRange(const Range& range)
		{
			JSON json = JSON::EmptyArray();
			JSON::array_type& array = json.arrayView();
			array.reserve(std::size(range));

			for (const auto& element : range)
			{
				array.emplace_back(element);
			}

			return json;
		}

		template <class Container>
		[[nodiscard]]
		Optional<Container> JSONArrayToContainer(const JSON& json)
		{
			if (not json.isArray())
			{
				return none;
			}

			const JSON::array_type& array = json.arrayView();
			Container result;
			result.reserve(array.size());

			for (const JSON& element : array)
			{
				if (auto value = element.getOpt<typename Container::value_type>())
				{
					result.push_back(*std::move(value));
				}
				else
				{
					return none;
				}
			}

			return result;
		}
	}

	template <class Type, class Allocator>
	JSON JSONSerializer<Array<Type, Allocator>>::ToJSON(const Array<Type, Allocator>& value)
		requires std::constructible_from<JSON, const Type&>
	{
		return detail::JSONArrayFromRange(value);
	}

	template <class Type, class Allocator>
	Optional<Array<Type, Allocator>> JSONSerializer<Array<Type, Allocator>>::FromJSONOpt(const JSON& json)
	{
		return detail::JSONArrayToContainer<Array<Type, Allocator>>(json);
	}

	template <class Type, class Allocator>
	JSON JSONSerializer<std::vector<Type, Allocator>>::ToJSON(const std::vector<Type, Allocator>& value)
		requires std::constructible_from<JSON, const Type&>
	{
		return detail::JSONArrayFromRange(value);
	}

	template <class Type, class Allocator>
	Optional<std::vector<Type, Allocator>> JSONSerializer<std::vector<Type, Allocator>>::FromJSONOpt(const JSON& json)
	{
		return detail::JSONArrayToContainer<std::vector<Type, Allocator>>(json);
	}

	template <class Type, size_t N>
	JSON JSONSerializer<std::array<Type, N>>::ToJSON(const std::array<Type, N>& value)
		requires std::constructible_from<JSON, const Type&>
	{
		return detail::JSONArrayFromRange(value);
	}

	template <class Type, size_t N>
	Optional<std::array<Type, N>> JSONSerializer<std::array<Type, N>>::FromJSONOpt(const JSON& json)
		requires std::default_initializable<Type>
	{
		if ((not json.isArray()) || (json.size() != N))
		{
			return none;
		}

		const JSON::array_type& array = json.arrayView();
		std::array<Type, N> result;

		for (size_t i = 0; i < N; ++i)
		{
			if (auto value = array[i].getOpt<Type>())
			{
				result[i] = *std::move(value);
			}
			else
			{
				return none;
			}
		}

		return result;
	}

	template <class Type>
	JSON JSONSerializer<Optional<Type>>::ToJSON(const Optional<Type>& value)
		requires std::constructible_from<JSON, const Type&>
	{
		if (value)
		{
			return JSON(*value);
		}

		return JSON();
	}

	template <class Type>
	Optional<Optional<Type>> JSONSerializer<Optional<Type>>::FromJSONOpt(const JSON& json)
	{
		if (json.isNull())
		{
			return Optional<Optional<Type>>{ std::in_place, none };
		}

		if (auto value = json.getOpt<Type>())
		{
			return Optional<Optional<Type>>{ std::in_place, std::move(*value) };
		}

		return none;
	}
}
