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

# include <Siv3D/JSONSerialization.hpp>

namespace s3d
{
	namespace detail
	{
		JSON JSONObject(const std::initializer_list<JSONMember> members)
		{
			JSON json = JSON::EmptyObject();
			JSON::object_type& object = json.objectView();
			object.reserve(members.size());

			for (const JSONMember& member : members)
			{
				object.push_back(member);
			}

			return json;
		}

		const JSON* JSONFindMember(const JSON& json, const StringView key) noexcept
		{
			if (not json.isObject())
			{
				return nullptr;
			}

			for (const JSONMember& member : json.objectView())
			{
				if (StringView{ member.key } == key)
				{
					return &member.value;
				}
			}

			return nullptr;
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	int128
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<int128>::ToJSON(const int128& value)
	{
		return detail::JSONObject({ { U"high", absl::Int128High64(value) }, { U"low", absl::Uint128Low64(value) } });
	}

	Optional<int128> JSONSerializer<int128>::FromJSONOpt(const JSON& json)
	{
		int64 high;
		uint64 low;

		if (detail::JSONReadMembers(json, U"high", high, U"low", low))
		{
			return MakeInt128(high, low);
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	uint128
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<uint128>::ToJSON(const uint128& value)
	{
		return detail::JSONObject({ { U"high", absl::Uint128High64(value) }, { U"low", absl::Uint128Low64(value) } });
	}

	Optional<uint128> JSONSerializer<uint128>::FromJSONOpt(const JSON& json)
	{
		uint64 high;
		uint64 low;

		if (detail::JSONReadMembers(json, U"high", high, U"low", low))
		{
			return MakeUint128(high, low);
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	BigInt
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<BigInt>::ToJSON(const BigInt& value)
	{
		return JSON(value.to_string());
	}

	Optional<BigInt> JSONSerializer<BigInt>::FromJSONOpt(const JSON& json)
	{
		if (not json.isString())
		{
			return none;
		}

		return BigInt{ json.getString() };
	}

	////////////////////////////////////////////////////////////////
	//
	//	BigFloat
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<BigFloat>::ToJSON(const BigFloat& value)
	{
		return JSON(value.to_string());
	}

	Optional<BigFloat> JSONSerializer<BigFloat>::FromJSONOpt(const JSON& json)
	{
		if (not json.isString())
		{
			return none;
		}

		return BigFloat{ json.getString() };
	}

	////////////////////////////////////////////////////////////////
	//
	//	HalfFloat
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<HalfFloat>::ToJSON(const HalfFloat& value)
	{
		return JSON(static_cast<float>(value));
	}

	Optional<HalfFloat> JSONSerializer<HalfFloat>::FromJSONOpt(const JSON& json)
	{
		if (const auto value = json.getOpt<float>())
		{
			return HalfFloat{ *value };
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Date
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Date>::ToJSON(const Date& value)
	{
		return detail::JSONObject({ { U"year", value.year }, { U"month", value.month }, { U"day", value.day } });
	}

	Optional<Date> JSONSerializer<Date>::FromJSONOpt(const JSON& json)
	{
		Date value;

		if (detail::JSONReadMembers(json, U"year", value.year, U"month", value.month, U"day", value.day))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	DateTime
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<DateTime>::ToJSON(const DateTime& value)
	{
		return detail::JSONObject({ { U"year", value.year }, { U"month", value.month }, { U"day", value.day }, { U"hour", value.hour }, { U"minute", value.minute }, { U"second", value.second }, { U"millisecond", value.millisecond } });
	}

	Optional<DateTime> JSONSerializer<DateTime>::FromJSONOpt(const JSON& json)
	{
		DateTime value;

		if (detail::JSONReadMembers(json, U"year", value.year, U"month", value.month, U"day", value.day, U"hour", value.hour, U"minute", value.minute, U"second", value.second, U"millisecond", value.millisecond))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	MD5Value
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<MD5Value>::ToJSON(const MD5Value& value)
	{
		return JSON(value.to_string());
	}

	Optional<MD5Value> JSONSerializer<MD5Value>::FromJSONOpt(const JSON& json)
	{
		if (not json.isString())
		{
			return none;
		}

		return MD5Value::Parse(json.getString());
	}

	////////////////////////////////////////////////////////////////
	//
	//	Mat3x2
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Mat3x2>::ToJSON(const Mat3x2& value)
	{
		return detail::JSONObject({ { U"_11", value._11 }, { U"_12", value._12 }, { U"_21", value._21 }, { U"_22", value._22 }, { U"_31", value._31 }, { U"_32", value._32 } });
	}

	Optional<Mat3x2> JSONSerializer<Mat3x2>::FromJSONOpt(const JSON& json)
	{
		Mat3x2 value;

		if (detail::JSONReadMembers(json, U"_11", value._11, U"_12", value._12, U"_21", value._21, U"_22", value._22, U"_31", value._31, U"_32", value._32))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Mat3x3
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Mat3x3>::ToJSON(const Mat3x3& value)
	{
		return detail::JSONObject({ { U"_11", value._11 }, { U"_12", value._12 }, { U"_13", value._13 }, { U"_21", value._21 }, { U"_22", value._22 }, { U"_23", value._23 }, { U"_31", value._31 }, { U"_32", value._32 }, { U"_33", value._33 } });
	}

	Optional<Mat3x3> JSONSerializer<Mat3x3>::FromJSONOpt(const JSON& json)
	{
		Mat3x3 value;

		if (detail::JSONReadMembers(json, U"_11", value._11, U"_12", value._12, U"_13", value._13, U"_21", value._21, U"_22", value._22, U"_23", value._23, U"_31", value._31, U"_32", value._32, U"_33", value._33))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	TriangleIndex
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<TriangleIndex>::ToJSON(const TriangleIndex& value)
	{
		return detail::JSONObject({ { U"i0", value.i0 }, { U"i1", value.i1 }, { U"i2", value.i2 } });
	}

	Optional<TriangleIndex> JSONSerializer<TriangleIndex>::FromJSONOpt(const JSON& json)
	{
		TriangleIndex value;

		if (detail::JSONReadMembers(json, U"i0", value.i0, U"i1", value.i1, U"i2", value.i2))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	TriangleIndex32
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<TriangleIndex32>::ToJSON(const TriangleIndex32& value)
	{
		return detail::JSONObject({ { U"i0", value.i0 }, { U"i1", value.i1 }, { U"i2", value.i2 } });
	}

	Optional<TriangleIndex32> JSONSerializer<TriangleIndex32>::FromJSONOpt(const JSON& json)
	{
		TriangleIndex32 value;

		if (detail::JSONReadMembers(json, U"i0", value.i0, U"i1", value.i1, U"i2", value.i2))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Shape2D
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Shape2D>::ToJSON(const Shape2D& value)
	{
		return detail::JSONObject({ { U"vertices", value.vertices() }, { U"indices", value.indices() } });
	}

	Optional<Shape2D> JSONSerializer<Shape2D>::FromJSONOpt(const JSON& json)
	{
		Array<Float2> vertices;
		Array<TriangleIndex> indices;

		if (detail::JSONReadMembers(json, U"vertices", vertices, U"indices", indices))
		{
			return Shape2D{ std::move(vertices), std::move(indices) };
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	UUIDValue
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<UUIDValue>::ToJSON(const UUIDValue& value)
	{
		return JSON(value.to_string());
	}

	Optional<UUIDValue> JSONSerializer<UUIDValue>::FromJSONOpt(const JSON& json)
	{
		if (not json.isString())
		{
			return none;
		}

		return UUIDValue::Parse(json.getString());
	}

	////////////////////////////////////////////////////////////////
	//
	//	Input
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Input>::ToJSON(const Input& value)
	{
		return detail::JSONObject({ { U"deviceType", FromEnum(value.deviceType()) }, { U"code", value.code() }, { U"playerIndex", value.playerIndex() } });
	}

	Optional<Input> JSONSerializer<Input>::FromJSONOpt(const JSON& json)
	{
		uint8 deviceType;
		uint8 code;
		uint8 playerIndex;

		if (detail::JSONReadMembers(json, U"deviceType", deviceType, U"code", code, U"playerIndex", playerIndex))
		{
			return Input{ ToEnum<InputDeviceType>(deviceType), code, playerIndex };
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	InputCombination
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<InputCombination>::ToJSON(const InputCombination& value)
	{
		return detail::JSONObject({ { U"input1", value.input1() }, { U"input2", value.input2() } });
	}

	Optional<InputCombination> JSONSerializer<InputCombination>::FromJSONOpt(const JSON& json)
	{
		Input input1;
		Input input2;

		if (detail::JSONReadMembers(json, U"input1", input1, U"input2", input2))
		{
			return InputCombination{ input1, input2 };
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	InputGroup
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<InputGroup>::ToJSON(const InputGroup& value)
	{
		return detail::JSONObject({ { U"inputs", value.inputs() }, { U"inputCombinations", value.inputCombinations() } });
	}

	Optional<InputGroup> JSONSerializer<InputGroup>::FromJSONOpt(const JSON& json)
	{
		Array<Input> inputs;
		Array<InputCombination> inputCombinations;

		if (detail::JSONReadMembers(json, U"inputs", inputs, U"inputCombinations", inputCombinations))
		{
			return InputGroup{ std::move(inputs), std::move(inputCombinations) };
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Float2
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Float2>::ToJSON(const Float2& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y } });
	}

	Optional<Float2> JSONSerializer<Float2>::FromJSONOpt(const JSON& json)
	{
		Float2 value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Float3
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Float3>::ToJSON(const Float3& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"z", value.z } });
	}

	Optional<Float3> JSONSerializer<Float3>::FromJSONOpt(const JSON& json)
	{
		Float3 value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"z", value.z))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Vec3
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Vec3>::ToJSON(const Vec3& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"z", value.z } });
	}

	Optional<Vec3> JSONSerializer<Vec3>::FromJSONOpt(const JSON& json)
	{
		Vec3 value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"z", value.z))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Float4
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Float4>::ToJSON(const Float4& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"z", value.z }, { U"w", value.w } });
	}

	Optional<Float4> JSONSerializer<Float4>::FromJSONOpt(const JSON& json)
	{
		Float4 value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"z", value.z, U"w", value.w))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Vec4
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Vec4>::ToJSON(const Vec4& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"z", value.z }, { U"w", value.w } });
	}

	Optional<Vec4> JSONSerializer<Vec4>::FromJSONOpt(const JSON& json)
	{
		Vec4 value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"z", value.z, U"w", value.w))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Color
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Color>::ToJSON(const Color& value)
	{
		return detail::JSONObject({ { U"r", value.r }, { U"g", value.g }, { U"b", value.b }, { U"a", value.a } });
	}

	Optional<Color> JSONSerializer<Color>::FromJSONOpt(const JSON& json)
	{
		Color value;

		if (detail::JSONReadMembers(json, U"r", value.r, U"g", value.g, U"b", value.b, U"a", value.a))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	ColorF
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<ColorF>::ToJSON(const ColorF& value)
	{
		return detail::JSONObject({ { U"r", value.r }, { U"g", value.g }, { U"b", value.b }, { U"a", value.a } });
	}

	Optional<ColorF> JSONSerializer<ColorF>::FromJSONOpt(const JSON& json)
	{
		ColorF value;

		if (detail::JSONReadMembers(json, U"r", value.r, U"g", value.g, U"b", value.b, U"a", value.a))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	HSV
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<HSV>::ToJSON(const HSV& value)
	{
		return detail::JSONObject({ { U"h", value.h }, { U"s", value.s }, { U"v", value.v }, { U"a", value.a } });
	}

	Optional<HSV> JSONSerializer<HSV>::FromJSONOpt(const JSON& json)
	{
		HSV value;

		if (detail::JSONReadMembers(json, U"h", value.h, U"s", value.s, U"v", value.v, U"a", value.a))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Point
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Point>::ToJSON(const Point& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y } });
	}

	Optional<Point> JSONSerializer<Point>::FromJSONOpt(const JSON& json)
	{
		Point value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Vec2
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Vec2>::ToJSON(const Vec2& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y } });
	}

	Optional<Vec2> JSONSerializer<Vec2>::FromJSONOpt(const JSON& json)
	{
		Vec2 value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Line
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Line>::ToJSON(const Line& value)
	{
		return detail::JSONObject({ { U"start", value.start }, { U"end", value.end } });
	}

	Optional<Line> JSONSerializer<Line>::FromJSONOpt(const JSON& json)
	{
		Line value;

		if (detail::JSONReadMembers(json, U"start", value.start, U"end", value.end))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	LineString
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<LineString>::ToJSON(const LineString& value)
	{
		return JSON(value.asArray());
	}

	Optional<LineString> JSONSerializer<LineString>::FromJSONOpt(const JSON& json)
	{
		if (auto vertices = json.getOpt<Array<Vec2>>())
		{
			return LineString{ std::move(*vertices) };
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Bezier2
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Bezier2>::ToJSON(const Bezier2& value)
	{
		return detail::JSONObject({ { U"p0", value.p0 }, { U"p1", value.p1 }, { U"p2", value.p2 } });
	}

	Optional<Bezier2> JSONSerializer<Bezier2>::FromJSONOpt(const JSON& json)
	{
		Bezier2 value;

		if (detail::JSONReadMembers(json, U"p0", value.p0, U"p1", value.p1, U"p2", value.p2))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Bezier3
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Bezier3>::ToJSON(const Bezier3& value)
	{
		return detail::JSONObject({ { U"p0", value.p0 }, { U"p1", value.p1 }, { U"p2", value.p2 }, { U"p3", value.p3 } });
	}

	Optional<Bezier3> JSONSerializer<Bezier3>::FromJSONOpt(const JSON& json)
	{
		Bezier3 value;

		if (detail::JSONReadMembers(json, U"p0", value.p0, U"p1", value.p1, U"p2", value.p2, U"p3", value.p3))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Rect
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Rect>::ToJSON(const Rect& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"w", value.w }, { U"h", value.h } });
	}

	Optional<Rect> JSONSerializer<Rect>::FromJSONOpt(const JSON& json)
	{
		Rect value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"w", value.w, U"h", value.h))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	RectF
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<RectF>::ToJSON(const RectF& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"w", value.w }, { U"h", value.h } });
	}

	Optional<RectF> JSONSerializer<RectF>::FromJSONOpt(const JSON& json)
	{
		RectF value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"w", value.w, U"h", value.h))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Circle
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Circle>::ToJSON(const Circle& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"r", value.r } });
	}

	Optional<Circle> JSONSerializer<Circle>::FromJSONOpt(const JSON& json)
	{
		Circle value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"r", value.r))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Ellipse
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Ellipse>::ToJSON(const Ellipse& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"a", value.a }, { U"b", value.b } });
	}

	Optional<Ellipse> JSONSerializer<Ellipse>::FromJSONOpt(const JSON& json)
	{
		Ellipse value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"a", value.a, U"b", value.b))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	SuperEllipse
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<SuperEllipse>::ToJSON(const SuperEllipse& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"a", value.a }, { U"b", value.b }, { U"n", value.n } });
	}

	Optional<SuperEllipse> JSONSerializer<SuperEllipse>::FromJSONOpt(const JSON& json)
	{
		SuperEllipse value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"a", value.a, U"b", value.b, U"n", value.n))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Triangle
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Triangle>::ToJSON(const Triangle& value)
	{
		return detail::JSONObject({ { U"p0", value.p0 }, { U"p1", value.p1 }, { U"p2", value.p2 } });
	}

	Optional<Triangle> JSONSerializer<Triangle>::FromJSONOpt(const JSON& json)
	{
		Triangle value;

		if (detail::JSONReadMembers(json, U"p0", value.p0, U"p1", value.p1, U"p2", value.p2))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Quad
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Quad>::ToJSON(const Quad& value)
	{
		return detail::JSONObject({ { U"p0", value.p0 }, { U"p1", value.p1 }, { U"p2", value.p2 }, { U"p3", value.p3 } });
	}

	Optional<Quad> JSONSerializer<Quad>::FromJSONOpt(const JSON& json)
	{
		Quad value;

		if (detail::JSONReadMembers(json, U"p0", value.p0, U"p1", value.p1, U"p2", value.p2, U"p3", value.p3))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	RoundRect
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<RoundRect>::ToJSON(const RoundRect& value)
	{
		return detail::JSONObject({ { U"x", value.x }, { U"y", value.y }, { U"w", value.w }, { U"h", value.h }, { U"r", value.r } });
	}

	Optional<RoundRect> JSONSerializer<RoundRect>::FromJSONOpt(const JSON& json)
	{
		RoundRect value;

		if (detail::JSONReadMembers(json, U"x", value.x, U"y", value.y, U"w", value.w, U"h", value.h, U"r", value.r))
		{
			return value;
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	Polygon
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<Polygon>::ToJSON(const Polygon& value)
	{
		return detail::JSONObject({ { U"outer", value.outer() }, { U"inners", value.inners() } });
	}

	Optional<Polygon> JSONSerializer<Polygon>::FromJSONOpt(const JSON& json)
	{
		Array<Vec2> outer;
		Array<Array<Vec2>> inners;

		if (detail::JSONReadMembers(json, U"outer", outer, U"inners", inners))
		{
			return Polygon{ outer, std::move(inners) };
		}

		return none;
	}

	////////////////////////////////////////////////////////////////
	//
	//	MultiPolygon
	//
	////////////////////////////////////////////////////////////////

	JSON JSONSerializer<MultiPolygon>::ToJSON(const MultiPolygon& value)
	{
		return JSON(value.asArray());
	}

	Optional<MultiPolygon> JSONSerializer<MultiPolygon>::FromJSONOpt(const JSON& json)
	{
		if (auto polygons = json.getOpt<Array<Polygon>>())
		{
			return MultiPolygon{ std::move(*polygons) };
		}

		return none;
	}
}
