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
# include <array>
# include <typeinfo>
# include <initializer_list>
# include <iterator>
# include <variant>
# include <vector>
# include "Common.hpp"
# include "Array.hpp"
# include "String.hpp"
# include "Blob.hpp"
# include "Error.hpp"
# include "Optional.hpp"
# include "Result.hpp"
# include "JSONValueType.hpp"
# include "JSONParseErrorReason.hpp"
# include "PredefinedYesNo.hpp"

namespace s3d
{
	class JSON;

	template <class JSONType>
	struct BasicJSONMember;

	/// @brief JSON オブジェクトのメンバー（キーと値）
	using JSONMember = BasicJSONMember<JSON>;

	////////////////////////////////////////////////////////////////
	//
	//	JSONSerializer
	//
	////////////////////////////////////////////////////////////////

	/// @brief 型と JSON の変換方法を定義するクラステンプレートです。
	/// @tparam Type 変換する型
	/// @remark 型 `Type` を JSON に対応させるには、`s3d` 名前空間で特殊化し、次の静的メンバ関数を定義します。
	/// @remark `static JSON ToJSON(const Type& value)` は値を JSON に変換します。JSON の構築に必要です。
	/// @remark `static Optional<Type> FromJSONOpt(const JSON& json)` と `static Type FromJSON(const JSON& json)` は JSON から値を取得します。値の取得にはどちらか一方が必要です。
	/// @remark `FromJSONOpt` は変換できない場合に none を返し、`FromJSON` は変換できない場合に Error を投げます。片方だけを定義した場合、もう片方の動作は定義した関数から導かれます。
	template <class Type>
	struct JSONSerializer {};

	namespace detail
	{
		struct JSONAccess;

		template <class Type>
		concept JSONHasToJSON = requires (const Type& value)
		{
			{ JSONSerializer<Type>::ToJSON(value) } -> std::same_as<JSON>;
		};

		template <class Type>
		concept JSONHasFromJSON = requires (const JSON& json)
		{
			{ JSONSerializer<Type>::FromJSON(json) } -> std::same_as<Type>;
		};

		template <class Type>
		concept JSONHasFromJSONOpt = requires (const JSON& json)
		{
			{ JSONSerializer<Type>::FromJSONOpt(json) } -> std::same_as<Optional<Type>>;
		};

		template <class Type>
		concept JSONUTF32String = std::is_convertible_v<const Type&, StringView>;

		template <class Type>
		concept JSONUTF8String = (std::is_convertible_v<const Type&, std::string_view> && (not JSONUTF32String<Type>));

		template <class Type>
		concept JSONBuiltinValue = (std::same_as<Type, bool> || Concept::Arithmetic<Type> || Concept::Enum<Type>
			|| std::same_as<Type, String> || std::same_as<Type, std::u32string> || std::same_as<Type, std::string>
			|| std::same_as<Type, Blob> || std::same_as<Type, JSON>);
	}

	////////////////////////////////////////////////////////////////
	//
	//	JSON
	//
	////////////////////////////////////////////////////////////////

	/// @brief 挿入順を保持する JSON の値です。
	/// @remark `operator []`、`arrayView()`、`objectView()`、イテレータは要素への参照を返します。参照は、同じ配列・オブジェクトへの要素の追加・削除や、親の値の変更・破棄で無効になります。
	/// @remark `json[U"b"] = json[U"a"];` のように、同じオブジェクトの参照を読みながら新しいキーを追加すると、追加による再配置で右辺の参照が無効になることがあります。`json[U"b"] = JSON(json[U"a"]);` のように先に複製してください。
	class JSON
	{
	public:

		/// @brief 配列の型
		using array_type		= Array<JSON>;

		/// @brief オブジェクトの型
		using object_type		= Array<JSONMember>;

		using iterator			= object_type::iterator;

		using const_iterator	= object_type::const_iterator;

		////////////////////////////////////////////////////////////////
		//
		//	(constructor)
		//
		////////////////////////////////////////////////////////////////

		/// @brief null を作成します。
		[[nodiscard]]
		JSON() noexcept = default;

		/// @brief null を作成します。
		[[nodiscard]]
		JSON(std::nullptr_t) noexcept;

		/// @brief 指定した型の空の値を作成します。
		/// @param valueType 値の型
		/// @remark 数値は 0、bool は false、文字列・配列・オブジェクト・バイナリデータは空になります。
		[[nodiscard]]
		explicit JSON(JSONValueType valueType);

		/// @brief bool の値を作成します。
		/// @param value 値
		template <class Bool>
			requires std::same_as<Bool, bool>
		[[nodiscard]]
		JSON(Bool value) noexcept;

		/// @brief 整数の値を作成します。
		/// @param value 値
		/// @remark 符号付き整数は NumberInt、符号なし整数は NumberUint になります。
		template <Concept::Integral Int>
			requires (not std::same_as<Int, bool>)
		[[nodiscard]]
		JSON(Int value) noexcept;

		/// @brief 浮動小数点数の値を作成します。
		/// @param value 値
		template <Concept::FloatingPoint Float>
		[[nodiscard]]
		JSON(Float value) noexcept;

		/// @brief 列挙型の値を、基底型の整数として作成します。
		/// @param value 値
		template <Concept::Enum Enum>
			requires (not std::same_as<Enum, JSONValueType>)
		[[nodiscard]]
		JSON(Enum value) noexcept;

		/// @brief 文字列の値を作成します。
		/// @param value 文字列
		[[nodiscard]]
		JSON(String&& value) noexcept;

		/// @brief 文字列の値を作成します。
		/// @tparam StringLike StringView に変換できる型（String, StringView, std::u32string, const char32* など）
		/// @param value 文字列
		template <detail::JSONUTF32String StringLike>
		[[nodiscard]]
		JSON(const StringLike& value);

		/// @brief UTF-8 文字列から文字列の値を作成します。
		/// @tparam UTF8StringLike std::string_view に変換できる型（std::string, const char* など）
		/// @param value UTF-8 文字列
		/// @throw Error value が不正な UTF-8 の場合
		template <detail::JSONUTF8String UTF8StringLike>
		[[nodiscard]]
		JSON(const UTF8StringLike& value);

		/// @brief バイナリデータの値を作成します。
		/// @param value バイナリデータ
		[[nodiscard]]
		JSON(Blob value) noexcept;

		/// @brief 初期化子リストから配列またはオブジェクトを作成します。
		/// @param init 要素
		/// @remark すべての要素が「文字列と値」の 2 要素の配列であればオブジェクトに、それ以外は配列になります。
		/// @remark `JSON{ 42 }` は `[42]`、`JSON{ { U"x", 42 } }` は `{"x":42}`、`JSON(42)` は `42` です。`JSON{ other }` は `other` の複製ではなく、`other` を要素に持つ配列です。
		[[nodiscard]]
		JSON(std::initializer_list<JSON> init);

		/// @brief イテレータ範囲の値から配列を作成します。
		/// @param first 範囲の先頭
		/// @param last 範囲の終端
		/// @pre 各要素は JSON に変換できる必要があります。
		template <std::input_iterator Iterator, std::sentinel_for<Iterator> Sentinel>
		[[nodiscard]]
		JSON(Iterator first, Sentinel last);

		/// @brief `JSONSerializer<Type>::ToJSON()` で値を変換して作成します。
		/// @param value 値
		template <class Type>
			requires detail::JSONHasToJSON<Type>
		[[nodiscard]]
		JSON(const Type& value);

		[[nodiscard]]
		JSON(const JSON&) = default;

		/// @brief 値をムーブします。
		/// @param other ムーブする値。ムーブ後は null になります。
		[[nodiscard]]
		JSON(JSON&& other) noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	operator =
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値をコピーします。
		/// @param other コピーする値
		/// @return *this
		/// @remark other は *this の子孫や祖先でもかまいません。
		JSON& operator =(const JSON& other);

		/// @brief 値をムーブします。
		/// @param other ムーブする値。ムーブ後は null になります。
		/// @return *this
		/// @remark other は *this の子孫でもかまいません。
		/// @pre other は *this の祖先であってはいけません。
		JSON& operator =(JSON&& other) noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	getType
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値の型を取得します。
		/// @return 値の型
		[[nodiscard]]
		JSONValueType getType() const noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	isNull, isBool, isNumber, isInt, isUint, isFloat, isString, isPrimitive, isArray, isObject, isBinary
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値の型が null であるかを返します。
		/// @return 値の型が null である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isNull() const noexcept;

		/// @brief 値の型が bool であるかを返します。
		/// @return 値の型が bool である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isBool() const noexcept;

		/// @brief 値が数値型（整数型、符号なし整数型、浮動小数点数型）であるかを返します。
		/// @return 値が数値型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isNumber() const noexcept;

		/// @brief 値が整数型（整数型、符号なし整数型）であるかを返します。
		/// @return 値が整数型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isInt() const noexcept;

		/// @brief 値が符号なし整数型であるかを返します。
		/// @return 値が符号なし整数型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isUint() const noexcept;

		/// @brief 値が浮動小数点数型であるかを返します。
		/// @return 値が浮動小数点数型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isFloat() const noexcept;

		/// @brief 値が文字列型であるかを返します。
		/// @return 値が文字列型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isString() const noexcept;

		/// @brief 値がプリミティブ型（null, bool, 数値型, 文字列型、バイナリデータ型）であるかを返します。
		/// @return 値がプリミティブ型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isPrimitive() const noexcept;

		/// @brief 値が配列型であるかを返します。
		/// @return 値が配列型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isArray() const noexcept;

		/// @brief 値がオブジェクト型であるかを返します。
		/// @return 値がオブジェクト型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isObject() const noexcept;

		/// @brief 値がバイナリデータ型であるかを返します。
		/// @return 値がバイナリデータ型である場合 true, それ以外の場合は false
		[[nodiscard]]
		bool isBinary() const noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	operator bool
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値が null でないかを返します。
		/// @return 値が null でない場合 true, それ以外の場合は false
		[[nodiscard]]
		explicit operator bool() const noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	hasElement, contains
		//
		////////////////////////////////////////////////////////////////

		/// @brief 指定したキーの要素が存在するかを返します。
		/// @param key UTF-8 のキー
		/// @return オブジェクトで要素が存在する場合 true, それ以外の場合は false
		[[nodiscard]]
		bool hasElement(std::string_view key) const;

		/// @brief 指定したキーの要素が存在するかを返します。
		/// @param key キー
		/// @return オブジェクトで要素が存在する場合 true, それ以外の場合は false
		[[nodiscard]]
		bool hasElement(StringView key) const noexcept;

		/// @brief 指定したキーの要素が存在するかを返します。
		/// @param key UTF-8 のキー
		/// @return オブジェクトで要素が存在する場合 true, それ以外の場合は false
		/// @remark `hasElement` と同じです。
		[[nodiscard]]
		bool contains(std::string_view key) const;

		/// @brief 指定したキーの要素が存在するかを返します。
		/// @param key キー
		/// @return オブジェクトで要素が存在する場合 true, それ以外の場合は false
		/// @remark `hasElement` と同じです。
		[[nodiscard]]
		bool contains(StringView key) const noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	size
		//
		////////////////////////////////////////////////////////////////

		/// @brief 配列の要素数またはオブジェクトのキーの数を返します。
		/// @return 配列の要素数またはオブジェクトのキーの数。null は 0、その他の値は 1
		[[nodiscard]]
		size_t size() const noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	getString
		//
		////////////////////////////////////////////////////////////////

		/// @brief 文字列の値を返します。
		/// @return 文字列への参照
		/// @throw Error 値が文字列でない場合
		[[nodiscard]]
		const String& getString() const& SIV3D_LIFETIMEBOUND;

		/// @brief 文字列の値を返します。
		/// @return 文字列
		/// @throw Error 値が文字列でない場合
		[[nodiscard]]
		String getString() &&;

		////////////////////////////////////////////////////////////////
		//
		//	getUTF8
		//
		////////////////////////////////////////////////////////////////

		/// @brief 文字列の値を UTF-8 文字列として返します。
		/// @return UTF-8 文字列
		/// @throw Error 値が文字列でない場合
		[[nodiscard]]
		std::string getUTF8() const;

		////////////////////////////////////////////////////////////////
		//
		//	getBinary
		//
		////////////////////////////////////////////////////////////////

		/// @brief バイナリデータの値を返します。
		/// @return バイナリデータへの参照
		/// @throw Error 値がバイナリデータでない場合
		[[nodiscard]]
		const Blob& getBinary() const& SIV3D_LIFETIMEBOUND;

		/// @brief バイナリデータの値を返します。
		/// @return バイナリデータ
		/// @throw Error 値がバイナリデータでない場合
		[[nodiscard]]
		Blob getBinary() &&;

		////////////////////////////////////////////////////////////////
		//
		//	get
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値を Type 型として取得します。
		/// @tparam Type 値の型
		/// @return 値
		/// @throw Error 値を Type 型に変換できない場合
		/// @remark bool は bool の値からのみ、数値型は数値と bool の値から、文字列型は文字列の値から取得します。その他の型は `JSONSerializer<Type>` で変換します。
		/// @remark 数値の範囲は検査しません。整数への変換は小数部分を切り捨てます。
		/// @pre 浮動小数点数から整数への変換では、切り捨て後の値が変換先の範囲内である必要があります。
		template <class Type>
		[[nodiscard]]
		Type get() const;

		////////////////////////////////////////////////////////////////
		//
		//	getOr
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値を Type 型として取得します。取得できなかった場合は defaultValue を返します。
		/// @tparam Type 値の型
		/// @tparam U 取得できなかった場合に返す値の型
		/// @param defaultValue 取得できなかった場合に返す値
		/// @return 値
		/// @remark 変換の規則と事前条件は `get()` と同じです。範囲検査には使用できません。
		template <class Type, class U>
		[[nodiscard]]
		Type getOr(U&& defaultValue) const;

		////////////////////////////////////////////////////////////////
		//
		//	getOpt
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値を Type 型として取得します。
		/// @tparam Type 値の型
		/// @return 値。取得できなかった場合は none
		/// @remark 変換の規則と事前条件は `get()` と同じです。範囲検査には使用できません。
		template <class Type>
		[[nodiscard]]
		Optional<Type> getOpt() const;

		////////////////////////////////////////////////////////////////
		//
		//	operator []
		//
		////////////////////////////////////////////////////////////////

		/// @brief オブジェクトの指定したキーの要素を返します。
		/// @param key UTF-8 のキー
		/// @return 要素への参照
		/// @throw Error 値が null でもオブジェクトでもない場合
		/// @remark キーがなければ null の要素を末尾に追加します。値が null の場合はオブジェクトになります。
		[[nodiscard]]
		JSON& operator [](std::string_view key) & SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの指定したキーの要素を返します。
		/// @param key UTF-8 のキー
		/// @return 要素への参照
		/// @throw Error オブジェクトでない場合、またはキーがない場合
		[[nodiscard]]
		const JSON& operator [](std::string_view key) const& SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの指定したキーの要素を取り出します。
		/// @param key UTF-8 のキー
		/// @return 要素
		/// @throw Error 値が null でもオブジェクトでもない場合
		/// @remark キーがなければ null を返します。
		[[nodiscard]]
		JSON operator [](std::string_view key) &&;

		/// @brief オブジェクトの指定したキーの要素を返します。
		/// @param key キー
		/// @return 要素への参照
		/// @throw Error 値が null でもオブジェクトでもない場合
		/// @remark キーがなければ null の要素を末尾に追加します。値が null の場合はオブジェクトになります。
		[[nodiscard]]
		JSON& operator [](StringView key) & SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの指定したキーの要素を返します。
		/// @param key キー
		/// @return 要素への参照
		/// @throw Error オブジェクトでない場合、またはキーがない場合
		[[nodiscard]]
		const JSON& operator [](StringView key) const& SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの指定したキーの要素を取り出します。
		/// @param key キー
		/// @return 要素
		/// @throw Error 値が null でもオブジェクトでもない場合
		/// @remark キーがなければ null を返します。
		[[nodiscard]]
		JSON operator [](StringView key) &&;

		/// @brief 配列の指定したインデックスの要素を返します。
		/// @param index インデックス
		/// @return 要素への参照
		/// @throw Error 配列でない場合、またはインデックスが範囲外の場合
		[[nodiscard]]
		JSON& operator [](size_t index) & SIV3D_LIFETIMEBOUND;

		/// @brief 配列の指定したインデックスの要素を返します。
		/// @param index インデックス
		/// @return 要素への参照
		/// @throw Error 配列でない場合、またはインデックスが範囲外の場合
		[[nodiscard]]
		const JSON& operator [](size_t index) const& SIV3D_LIFETIMEBOUND;

		/// @brief 配列の指定したインデックスの要素を取り出します。
		/// @param index インデックス
		/// @return 要素
		/// @throw Error 配列でない場合、またはインデックスが範囲外の場合
		[[nodiscard]]
		JSON operator [](size_t index) &&;

		////////////////////////////////////////////////////////////////
		//
		//	arrayView
		//
		////////////////////////////////////////////////////////////////

		/// @brief 配列の要素を返します。
		/// @return 配列への参照
		/// @throw Error 配列でない場合
		[[nodiscard]]
		array_type& arrayView() SIV3D_LIFETIMEBOUND;

		/// @brief 配列の要素を返します。
		/// @return 配列への参照
		/// @throw Error 配列でない場合
		[[nodiscard]]
		const array_type& arrayView() const SIV3D_LIFETIMEBOUND;

		////////////////////////////////////////////////////////////////
		//
		//	objectView
		//
		////////////////////////////////////////////////////////////////

		/// @brief オブジェクトのメンバーを挿入順で返します。
		/// @return メンバーの配列への参照
		/// @throw Error オブジェクトでない場合
		/// @remark メンバーのキーを変更して重複させてはいけません。
		[[nodiscard]]
		object_type& objectView() SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトのメンバーを挿入順で返します。
		/// @return メンバーの配列への参照
		/// @throw Error オブジェクトでない場合
		[[nodiscard]]
		const object_type& objectView() const SIV3D_LIFETIMEBOUND;

		////////////////////////////////////////////////////////////////
		//
		//	push_back
		//
		////////////////////////////////////////////////////////////////

		/// @brief 配列の末尾に要素を追加します。
		/// @param value 追加する要素
		/// @throw Error 値が null でも配列でもない場合
		/// @remark 値が null の場合は配列になります。
		void push_back(JSON value);

		////////////////////////////////////////////////////////////////
		//
		//	pop_back
		//
		////////////////////////////////////////////////////////////////

		/// @brief 配列の末尾の要素を削除します。
		/// @throw Error 配列でない場合、または配列が空の場合
		void pop_back();

		////////////////////////////////////////////////////////////////
		//
		//	clear
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値の型はそのままで、値を空にします。
		/// @remark 文字列・配列・オブジェクト・バイナリデータは空に、数値型は 0 に、bool 型は false になります。null は変わりません。
		void clear() noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	erase
		//
		////////////////////////////////////////////////////////////////

		/// @brief 指定したキーの要素を削除します。
		/// @param key UTF-8 のキー
		/// @remark オブジェクトでない場合やキーがない場合は何もしません。
		void erase(std::string_view key);

		/// @brief 指定したキーの要素を削除します。
		/// @param key キー
		/// @remark オブジェクトでない場合やキーがない場合は何もしません。
		void erase(StringView key);

		/// @brief 指定したインデックスの要素を削除します。
		/// @param index インデックス
		/// @throw Error 配列でない場合、またはインデックスが範囲外の場合
		void erase(size_t index);

		////////////////////////////////////////////////////////////////
		//
		//	begin, end, cbegin, cend
		//
		////////////////////////////////////////////////////////////////

		/// @brief オブジェクトの最初のメンバーを指すイテレータを返します。
		/// @return イテレータ
		/// @throw Error オブジェクトでない場合
		/// @remark 配列の要素は `arrayView()` で走査します。
		[[nodiscard]]
		iterator begin() SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの終端を指すイテレータを返します。
		/// @return イテレータ
		/// @throw Error オブジェクトでない場合
		[[nodiscard]]
		iterator end() SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの最初のメンバーを指すイテレータを返します。
		/// @return イテレータ
		/// @throw Error オブジェクトでない場合
		/// @remark 配列の要素は `arrayView()` で走査します。
		[[nodiscard]]
		const_iterator begin() const SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの終端を指すイテレータを返します。
		/// @return イテレータ
		/// @throw Error オブジェクトでない場合
		[[nodiscard]]
		const_iterator end() const SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの最初のメンバーを指すイテレータを返します。
		/// @return イテレータ
		/// @throw Error オブジェクトでない場合
		[[nodiscard]]
		const_iterator cbegin() const SIV3D_LIFETIMEBOUND;

		/// @brief オブジェクトの終端を指すイテレータを返します。
		/// @return イテレータ
		/// @throw Error オブジェクトでない場合
		[[nodiscard]]
		const_iterator cend() const SIV3D_LIFETIMEBOUND;

		////////////////////////////////////////////////////////////////
		//
		//	flatten
		//
		////////////////////////////////////////////////////////////////

		/// @brief JSON ポインタとプリミティブ型の値のペアからなる JSON オブジェクトに変換した結果を返します。
		/// @return JSON オブジェクト
		/// @throw Error 不正なコードポイントを含む文字列がある場合
		/// @remark 空の配列とオブジェクトは null になり、`unflatten()` では復元できません。
		[[nodiscard]]
		JSON flatten() const;

		////////////////////////////////////////////////////////////////
		//
		//	unflatten
		//
		////////////////////////////////////////////////////////////////

		/// @brief JSON ポインタと値のオブジェクトから階層を復元します。
		/// @return JSON オブジェクト
		/// @throw Error キーが JSON ポインタでない場合や、値がプリミティブ型でない場合
		/// @remark 空のコンテナは null になり、数字のキーは配列のインデックスと解釈されることがあります。
		[[nodiscard]]
		JSON unflatten() const;

		////////////////////////////////////////////////////////////////
		//
		//	format, formatUTF8, formatMinified, formatUTF8Minified
		//
		////////////////////////////////////////////////////////////////

		/// @brief JSON データを文字列にフォーマットした結果を返します。
		/// @param indent インデントの文字（空白またはタブ）
		/// @param spaceCount インデントの文字数
		/// @param ensureAscii ASCII 文字のみにエンコードするか
		/// @return フォーマットされた JSON データ
		/// @throw Error 不正なコードポイントを含む文字列がある場合
		/// @remark 有限でない浮動小数点数は null になります。
		[[nodiscard]]
		String format(char32 indent = U' ', size_t spaceCount = 2, EnsureAscii ensureAscii = EnsureAscii::No) const;

		/// @brief JSON データを UTF-8 文字列にフォーマットした結果を返します。
		/// @param indent インデントの文字（空白またはタブ）
		/// @param spaceCount インデントの文字数
		/// @param ensureAscii ASCII 文字のみにエンコードするか
		/// @return フォーマットされた JSON データ
		/// @throw Error 不正なコードポイントを含む文字列がある場合
		/// @remark 有限でない浮動小数点数は null になります。
		[[nodiscard]]
		std::string formatUTF8(char32 indent = U' ', size_t spaceCount = 2, EnsureAscii ensureAscii = EnsureAscii::No) const;

		/// @brief JSON データを最小限の文字列にフォーマットした結果を返します。
		/// @param ensureAscii ASCII 文字のみにエンコードするか
		/// @return フォーマットされた JSON データ
		/// @throw Error 不正なコードポイントを含む文字列がある場合
		/// @remark 有限でない浮動小数点数は null になります。
		[[nodiscard]]
		String formatMinified(EnsureAscii ensureAscii = EnsureAscii::No) const;

		/// @brief JSON データを最小限の UTF-8 文字列にフォーマットした結果を返します。
		/// @param ensureAscii ASCII 文字のみにエンコードするか
		/// @return フォーマットされた JSON データ
		/// @throw Error 不正なコードポイントを含む文字列がある場合
		/// @remark 有限でない浮動小数点数は null になります。
		[[nodiscard]]
		std::string formatUTF8Minified(EnsureAscii ensureAscii = EnsureAscii::No) const;

		////////////////////////////////////////////////////////////////
		//
		//	save, saveMinified
		//
		////////////////////////////////////////////////////////////////

		/// @brief JSON データをファイルに保存します。
		/// @param path 保存するファイルのパス
		/// @param indent インデントの文字（空白またはタブ）
		/// @param spaceCount インデントの文字数
		/// @param ensureAscii ASCII 文字のみにエンコードするか
		/// @return 保存に成功した場合 true, ファイルを開けなかった場合は false
		/// @throw Error 不正なコードポイントを含む文字列がある場合。ファイルは変更されません。
		bool save(FilePathView path, char32 indent = U' ', size_t spaceCount = 2, EnsureAscii ensureAscii = EnsureAscii::No) const;

		/// @brief JSON データを最小限の形式でファイルに保存します。
		/// @param path 保存するファイルのパス
		/// @param ensureAscii ASCII 文字のみにエンコードするか
		/// @return 保存に成功した場合 true, ファイルを開けなかった場合は false
		/// @throw Error 不正なコードポイントを含む文字列がある場合。ファイルは変更されません。
		bool saveMinified(FilePathView path, EnsureAscii ensureAscii = EnsureAscii::No) const;

		////////////////////////////////////////////////////////////////
		//
		//	toBSON, toCBOR, toMessagePack
		//
		////////////////////////////////////////////////////////////////

		/// @brief BSON 形式にシリアライズした結果を返します。
		/// @return BSON データ
		/// @throw Error ルートがオブジェクトでない場合や、不正なコードポイントを含む文字列がある場合
		/// @remark INT64_MAX を超える符号なし整数は BSON Timestamp（型コード 0x11）として表現されます。
		[[nodiscard]]
		Blob toBSON() const;

		/// @brief CBOR 形式にシリアライズした結果を返します。
		/// @return CBOR データ
		/// @throw Error 不正なコードポイントを含む文字列がある場合
		[[nodiscard]]
		Blob toCBOR() const;

		/// @brief MessagePack 形式にシリアライズした結果を返します。
		/// @return MessagePack データ
		/// @throw Error 不正なコードポイントを含む文字列がある場合
		[[nodiscard]]
		Blob toMessagePack() const;

		////////////////////////////////////////////////////////////////
		//
		//	swap
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値を交換します。
		/// @param other 交換する値
		/// @pre other は *this の祖先や子孫であってはいけません。
		void swap(JSON& other) noexcept;

		/// @brief 2 つの値を交換します。
		/// @param lhs 値
		/// @param rhs 値
		/// @pre lhs と rhs は互いの祖先や子孫であってはいけません。
		friend void swap(JSON& lhs, JSON& rhs) noexcept
		{
			lhs.swap(rhs);
		}

		////////////////////////////////////////////////////////////////
		//
		//	operator ==
		//
		////////////////////////////////////////////////////////////////

		/// @brief 値を比較します。
		/// @remark 数値は型が異なっても値で比較します。オブジェクトではキーの挿入順も比較に含まれます。
		[[nodiscard]]
		friend bool operator ==(const JSON& lhs, const JSON& rhs) noexcept;

		////////////////////////////////////////////////////////////////
		//
		//	Load
		//
		////////////////////////////////////////////////////////////////

		/// @brief JSON ファイルを読み込みます。
		/// @param path ファイルパス
		/// @return 読み込んだ値
		/// @throw ParseError ファイルを読み込めない、またはパースできない場合
		/// @remark UTF-8（BOM は任意）と BOM 付き UTF-16LE / UTF-16BE を読み込みます。構文は `Parse()` と同じです。
		[[nodiscard]]
		static JSON Load(FilePathView path);

		/// @brief JSON データを読み込みます。
		/// @param reader Reader オブジェクト
		/// @return 読み込んだ値
		/// @throw ParseError reader が null か、入力を読み込めない、またはパースできない場合
		/// @remark Reader の現在位置から末尾までを読み込みます。UTF-8（BOM は任意）と BOM 付き UTF-16LE / UTF-16BE を読み込みます。
		[[nodiscard]]
		static JSON Load(std::unique_ptr<IReader> reader);

		/// @brief JSON データを読み込みます。
		/// @tparam Reader Reader オブジェクトの型
		/// @param reader Reader オブジェクト
		/// @return 読み込んだ値
		/// @throw ParseError 入力を読み込めない、またはパースできない場合
		/// @remark Reader の現在位置から末尾までを読み込みます。UTF-8（BOM は任意）と BOM 付き UTF-16LE / UTF-16BE を読み込みます。
		template <ReaderObject Reader>
		[[nodiscard]]
		static JSON Load(Reader&& reader);

		////////////////////////////////////////////////////////////////
		//
		//	LoadResult
		//
		////////////////////////////////////////////////////////////////

		/// @brief JSON ファイルを読み込みます。
		/// @param path ファイルパス
		/// @return 読み込んだ値。ファイルを読み込めない、またはパースできない場合はエラーの詳細
		[[nodiscard]]
		static Result<JSON, JSONParseErrorReason> LoadResult(FilePathView path);

		/// @brief JSON データを読み込みます。
		/// @param reader Reader オブジェクト
		/// @return 読み込んだ値。reader が null か、入力を読み込めない、またはパースできない場合はエラーの詳細
		[[nodiscard]]
		static Result<JSON, JSONParseErrorReason> LoadResult(std::unique_ptr<IReader> reader);

		/// @brief JSON データを読み込みます。
		/// @tparam Reader Reader オブジェクトの型
		/// @param reader Reader オブジェクト
		/// @return 読み込んだ値。入力を読み込めない、またはパースできない場合はエラーの詳細
		template <ReaderObject Reader>
		[[nodiscard]]
		static Result<JSON, JSONParseErrorReason> LoadResult(Reader&& reader);

		////////////////////////////////////////////////////////////////
		//
		//	Parse
		//
		////////////////////////////////////////////////////////////////

		/// @brief UTF-8 の JSON 文字列をパースします。
		/// @param s UTF-8 の JSON 文字列
		/// @return パースした値
		/// @throw ParseError 構文・文字コード・数値の表現範囲が不正な場合。メッセージにエラーの行と文字位置を含みます。
		/// @remark C / C++ 形式のコメントを許可します。重複キーは最初の位置に最後の値を採用します。
		/// @remark 整数は int64 / uint64、その他の数値は double で保持します。整数の範囲を超える値は double になり精度を失うことがあります。
		[[nodiscard]]
		static JSON Parse(std::string_view s);

		/// @brief JSON 文字列をパースします。
		/// @param s JSON 文字列
		/// @return パースした値
		/// @throw ParseError 構文・数値の表現範囲が不正な場合。メッセージにエラーの行と文字位置を含みます。
		/// @remark 構文は `Parse(std::string_view)` と同じです。
		[[nodiscard]]
		static JSON Parse(StringView s);

		////////////////////////////////////////////////////////////////
		//
		//	ParseResult
		//
		////////////////////////////////////////////////////////////////

		/// @brief UTF-8 の JSON 文字列をパースします。
		/// @param s UTF-8 の JSON 文字列
		/// @return パースした値。パースできない場合は最初のエラーの詳細
		/// @remark 構文は `Parse()` と同じです。
		[[nodiscard]]
		static Result<JSON, JSONParseErrorReason> ParseResult(std::string_view s);

		/// @brief JSON 文字列をパースします。
		/// @param s JSON 文字列
		/// @return パースした値。パースできない場合は最初のエラーの詳細
		/// @remark 構文は `Parse()` と同じです。
		[[nodiscard]]
		static Result<JSON, JSONParseErrorReason> ParseResult(StringView s);

		////////////////////////////////////////////////////////////////
		//
		//	FromBSON, FromCBOR, FromMessagePack
		//
		////////////////////////////////////////////////////////////////

		/// @brief BSON 形式のデータから値をデシリアライズします。
		/// @param bson BSON データ
		/// @return 値
		/// @throw ParseError データが不正な場合
		[[nodiscard]]
		static JSON FromBSON(const Blob& bson);

		/// @brief CBOR 形式のデータから値をデシリアライズします。
		/// @param cbor CBOR データ
		/// @return 値
		/// @throw ParseError データが不正な場合
		[[nodiscard]]
		static JSON FromCBOR(const Blob& cbor);

		/// @brief MessagePack 形式のデータから値をデシリアライズします。
		/// @param msgpack MessagePack データ
		/// @return 値
		/// @throw ParseError データが不正な場合
		[[nodiscard]]
		static JSON FromMessagePack(const Blob& msgpack);

		////////////////////////////////////////////////////////////////
		//
		//	EmptyArray, EmptyObject, EmptyBinary
		//
		////////////////////////////////////////////////////////////////

		/// @brief 空の配列を作成します。
		/// @return 空の配列
		[[nodiscard]]
		static JSON EmptyArray();

		/// @brief 空のオブジェクトを作成します。
		/// @return 空のオブジェクト
		[[nodiscard]]
		static JSON EmptyObject();

		/// @brief 空のバイナリデータを作成します。
		/// @return 空のバイナリデータ
		[[nodiscard]]
		static JSON EmptyBinary();

		////////////////////////////////////////////////////////////////
		//
		//	Formatter
		//
		////////////////////////////////////////////////////////////////

		/// @brief JSON の値を文字列に変換します。
		/// @param formatData 文字列バッファ
		/// @param value JSON の値
		/// @remark この関数は Format 用の関数です。通常、ユーザーが直接呼び出す必要はありません。
		friend void Formatter(FormatData& formatData, const JSON& value);

	private:

		friend struct detail::JSONAccess;

		std::variant<std::monostate, bool, int64, uint64, double, String, array_type, object_type, Blob> m_value;

		template <class Type>
		[[nodiscard]]
		Optional<Type> getBuiltinOpt() const;
	};

	////////////////////////////////////////////////////////////////
	//
	//	BasicJSONMember
	//
	////////////////////////////////////////////////////////////////

	/// @brief JSON オブジェクトのメンバーです。`JSONMember` として使用します。
	/// @tparam JSONType JSON の型
	template <class JSONType>
	struct BasicJSONMember
	{
		/// @brief キー
		String key;

		/// @brief 値
		JSONType value;

		[[nodiscard]]
		friend bool operator ==(const BasicJSONMember&, const BasicJSONMember&) = default;
	};

	////////////////////////////////////////////////////////////////
	//
	//	ToJSON
	//
	////////////////////////////////////////////////////////////////

	/// @brief 値を JSON に変換します。
	/// @param value 値
	/// @return JSON の値
	template <class Type>
		requires std::constructible_from<JSON, const Type&>
	[[nodiscard]]
	JSON ToJSON(const Type& value);

	////////////////////////////////////////////////////////////////
	//
	//	FromJSON
	//
	////////////////////////////////////////////////////////////////

	/// @brief JSON から値を取得します。
	/// @param json JSON の値
	/// @return 取得した値
	/// @throw Error 変換できない場合
	/// @remark `json.get<Type>()` と同じです。
	template <class Type>
	[[nodiscard]]
	Type FromJSON(const JSON& json);

	////////////////////////////////////////////////////////////////
	//
	//	FromJSONOr
	//
	////////////////////////////////////////////////////////////////

	/// @brief JSON から値を取得します。変換できない場合は defaultValue を返します。
	/// @param json JSON の値
	/// @param defaultValue 変換できない場合の既定値
	/// @return 取得した値または既定値
	/// @remark 変換の規則と事前条件は JSON::get() と同じです。
	template <class Type>
		requires (not std::is_reference_v<Type>)
	[[nodiscard]]
	Type FromJSONOr(const JSON& json, Type&& defaultValue);

	/// @copydoc FromJSONOr(const JSON&, Type&&)
	template <class Type>
	[[nodiscard]]
	Type FromJSONOr(const JSON& json, const Type& defaultValue);

	////////////////////////////////////////////////////////////////
	//
	//	FromJSONOpt
	//
	////////////////////////////////////////////////////////////////

	/// @brief JSON から値を取得します。
	/// @param json JSON の値
	/// @return 取得した値。変換できない場合は none
	/// @remark `json.getOpt<Type>()` と同じです。
	template <class Type>
	[[nodiscard]]
	Optional<Type> FromJSONOpt(const JSON& json);

	////////////////////////////////////////////////////////////////
	//
	//	JSONSerializer (containers)
	//
	////////////////////////////////////////////////////////////////

	/// @brief Array を JSON の配列と相互に変換します。
	template <class Type, class Allocator>
	struct JSONSerializer<Array<Type, Allocator>>
	{
		[[nodiscard]]
		static JSON ToJSON(const Array<Type, Allocator>& value)
			requires std::constructible_from<JSON, const Type&>;

		[[nodiscard]]
		static Optional<Array<Type, Allocator>> FromJSONOpt(const JSON& json);
	};

	/// @brief std::vector を JSON の配列と相互に変換します。
	template <class Type, class Allocator>
	struct JSONSerializer<std::vector<Type, Allocator>>
	{
		[[nodiscard]]
		static JSON ToJSON(const std::vector<Type, Allocator>& value)
			requires std::constructible_from<JSON, const Type&>;

		[[nodiscard]]
		static Optional<std::vector<Type, Allocator>> FromJSONOpt(const JSON& json);
	};

	/// @brief std::array を JSON の配列と相互に変換します。要素数が異なる配列からは変換できません。
	template <class Type, size_t N>
	struct JSONSerializer<std::array<Type, N>>
	{
		[[nodiscard]]
		static JSON ToJSON(const std::array<Type, N>& value)
			requires std::constructible_from<JSON, const Type&>;

		[[nodiscard]]
		static Optional<std::array<Type, N>> FromJSONOpt(const JSON& json)
			requires std::default_initializable<Type>;
	};

	/// @brief Optional を JSON と相互に変換します。none は null になります。
	template <class Type>
	struct JSONSerializer<Optional<Type>>
	{
		[[nodiscard]]
		static JSON ToJSON(const Optional<Type>& value)
			requires std::constructible_from<JSON, const Type&>;

		[[nodiscard]]
		static Optional<Optional<Type>> FromJSONOpt(const JSON& json);
	};

	inline namespace Literals
	{
		inline namespace JSONLiterals
		{
			////////////////////////////////////////////////////////////////
			//
			//	_json
			//
			////////////////////////////////////////////////////////////////

			/// @brief JSON 文字列リテラルをパースして JSON の値を作成します。
			/// @param str JSON 文字列リテラル
			/// @param length JSON 文字列リテラルの長さ
			/// @return JSON の値
			/// @throw ParseError パースできない場合
			[[nodiscard]]
			JSON operator ""_json(const char* str, size_t length);

			/// @brief JSON 文字列リテラルをパースして JSON の値を作成します。
			/// @param str JSON 文字列リテラル
			/// @param length JSON 文字列リテラルの長さ
			/// @return JSON の値
			/// @throw ParseError パースできない場合
			[[nodiscard]]
			JSON operator ""_json(const char32_t* str, size_t length);
		}
	}
}

# include "detail/JSON.ipp"
