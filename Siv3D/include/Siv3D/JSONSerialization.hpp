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
# include "JSON.hpp"
# include "Int128.hpp"
# include "BigInt.hpp"
# include "BigFloat.hpp"
# include "HalfFloat.hpp"
# include "Date.hpp"
# include "DateTime.hpp"
# include "MD5Value.hpp"
# include "Mat3x2.hpp"
# include "Mat3x3.hpp"
# include "PointVector.hpp"
# include "Circular.hpp"
# include "OffsetCircular.hpp"
# include "Cylindrical.hpp"
# include "Spherical.hpp"
# include "2DShapesFwd.hpp"
# include "ColorHSV.hpp"
# include "LineString.hpp"
# include "Polygon.hpp"
# include "MultiPolygon.hpp"
# include "Bezier.hpp"
# include "TriangleIndex.hpp"
# include "TriangleIndex32.hpp"
# include "Shape2D.hpp"
# include "UUIDValue.hpp"
# include "InputGroups.hpp"

namespace s3d
{
	namespace detail
	{
		[[nodiscard]]
		JSON JSONObject(std::initializer_list<JSONMember> members);

		[[nodiscard]]
		const JSON* JSONFindMember(const JSON& json, StringView key) noexcept;

		[[nodiscard]]
		inline bool JSONReadMembers(const JSON&) noexcept
		{
			return true;
		}

		/// @brief オブジェクトの各キーの値を読み取ります。キーと出力先の組を順に渡します。
		/// @return すべての値を読み取れた場合 true, それ以外の場合は false
		template <class Type, class... Rest>
		[[nodiscard]]
		bool JSONReadMembers(const JSON& json, const StringView key, Type& dst, Rest&&... rest)
		{
			const JSON* member = JSONFindMember(json, key);

			if (not member)
			{
				return false;
			}

			if (auto value = member->getOpt<Type>())
			{
				dst = *std::move(value);
				return JSONReadMembers(json, std::forward<Rest>(rest)...);
			}

			return false;
		}
	}

	////////////////////////////////////////////////////////////////
	//
	//	int128
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<int128>
	{
		[[nodiscard]]
		static JSON ToJSON(const int128& value);

		[[nodiscard]]
		static Optional<int128> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	uint128
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<uint128>
	{
		[[nodiscard]]
		static JSON ToJSON(const uint128& value);

		[[nodiscard]]
		static Optional<uint128> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	BigInt
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<BigInt>
	{
		[[nodiscard]]
		static JSON ToJSON(const BigInt& value);

		[[nodiscard]]
		static Optional<BigInt> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	BigFloat
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<BigFloat>
	{
		[[nodiscard]]
		static JSON ToJSON(const BigFloat& value);

		[[nodiscard]]
		static Optional<BigFloat> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	HalfFloat
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<HalfFloat>
	{
		[[nodiscard]]
		static JSON ToJSON(const HalfFloat& value);

		[[nodiscard]]
		static Optional<HalfFloat> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Date
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Date>
	{
		[[nodiscard]]
		static JSON ToJSON(const Date& value);

		[[nodiscard]]
		static Optional<Date> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	DateTime
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<DateTime>
	{
		[[nodiscard]]
		static JSON ToJSON(const DateTime& value);

		[[nodiscard]]
		static Optional<DateTime> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	MD5Value
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<MD5Value>
	{
		[[nodiscard]]
		static JSON ToJSON(const MD5Value& value);

		[[nodiscard]]
		static Optional<MD5Value> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Mat3x2
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Mat3x2>
	{
		[[nodiscard]]
		static JSON ToJSON(const Mat3x2& value);

		[[nodiscard]]
		static Optional<Mat3x2> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Mat3x3
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Mat3x3>
	{
		[[nodiscard]]
		static JSON ToJSON(const Mat3x3& value);

		[[nodiscard]]
		static Optional<Mat3x3> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	TriangleIndex
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<TriangleIndex>
	{
		[[nodiscard]]
		static JSON ToJSON(const TriangleIndex& value);

		[[nodiscard]]
		static Optional<TriangleIndex> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	TriangleIndex32
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<TriangleIndex32>
	{
		[[nodiscard]]
		static JSON ToJSON(const TriangleIndex32& value);

		[[nodiscard]]
		static Optional<TriangleIndex32> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Shape2D
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Shape2D>
	{
		[[nodiscard]]
		static JSON ToJSON(const Shape2D& value);

		[[nodiscard]]
		static Optional<Shape2D> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	UUIDValue
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<UUIDValue>
	{
		[[nodiscard]]
		static JSON ToJSON(const UUIDValue& value);

		[[nodiscard]]
		static Optional<UUIDValue> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Input
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Input>
	{
		[[nodiscard]]
		static JSON ToJSON(const Input& value);

		[[nodiscard]]
		static Optional<Input> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	InputCombination
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<InputCombination>
	{
		[[nodiscard]]
		static JSON ToJSON(const InputCombination& value);

		[[nodiscard]]
		static Optional<InputCombination> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	InputGroup
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<InputGroup>
	{
		[[nodiscard]]
		static JSON ToJSON(const InputGroup& value);

		[[nodiscard]]
		static Optional<InputGroup> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Float2
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Float2>
	{
		[[nodiscard]]
		static JSON ToJSON(const Float2& value);

		[[nodiscard]]
		static Optional<Float2> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Float3
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Float3>
	{
		[[nodiscard]]
		static JSON ToJSON(const Float3& value);

		[[nodiscard]]
		static Optional<Float3> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Vec3
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Vec3>
	{
		[[nodiscard]]
		static JSON ToJSON(const Vec3& value);

		[[nodiscard]]
		static Optional<Vec3> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Float4
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Float4>
	{
		[[nodiscard]]
		static JSON ToJSON(const Float4& value);

		[[nodiscard]]
		static Optional<Float4> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Vec4
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Vec4>
	{
		[[nodiscard]]
		static JSON ToJSON(const Vec4& value);

		[[nodiscard]]
		static Optional<Vec4> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Color
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Color>
	{
		[[nodiscard]]
		static JSON ToJSON(const Color& value);

		[[nodiscard]]
		static Optional<Color> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	ColorF
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<ColorF>
	{
		[[nodiscard]]
		static JSON ToJSON(const ColorF& value);

		[[nodiscard]]
		static Optional<ColorF> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	HSV
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<HSV>
	{
		[[nodiscard]]
		static JSON ToJSON(const HSV& value);

		[[nodiscard]]
		static Optional<HSV> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	CircularBase
	//
	////////////////////////////////////////////////////////////////

	template <Concept::FloatingPoint Float, int32 Oclock>
	struct JSONSerializer<CircularBase<Float, Oclock>>
	{
		[[nodiscard]]
		static JSON ToJSON(const CircularBase<Float, Oclock>& value)
		{
			return detail::JSONObject({ { U"r", value.r }, { U"theta", value.theta } });
		}

		[[nodiscard]]
		static Optional<CircularBase<Float, Oclock>> FromJSONOpt(const JSON& json)
		{
			CircularBase<Float, Oclock> value;

			if (detail::JSONReadMembers(json, U"r", value.r, U"theta", value.theta))
			{
				return value;
			}

			return none;
		}
	};

	////////////////////////////////////////////////////////////////
	//
	//	OffsetCircularBase
	//
	////////////////////////////////////////////////////////////////

	template <Concept::FloatingPoint Float, int32 Oclock>
	struct JSONSerializer<OffsetCircularBase<Float, Oclock>>
	{
		[[nodiscard]]
		static JSON ToJSON(const OffsetCircularBase<Float, Oclock>& value)
		{
			return detail::JSONObject({ { U"center", value.center }, { U"r", value.r }, { U"theta", value.theta } });
		}

		[[nodiscard]]
		static Optional<OffsetCircularBase<Float, Oclock>> FromJSONOpt(const JSON& json)
		{
			OffsetCircularBase<Float, Oclock> value;

			if (detail::JSONReadMembers(json, U"center", value.center, U"r", value.r, U"theta", value.theta))
			{
				return value;
			}

			return none;
		}
	};

	////////////////////////////////////////////////////////////////
	//
	//	CylindricalBase
	//
	////////////////////////////////////////////////////////////////

	template <Concept::FloatingPoint Float>
	struct JSONSerializer<CylindricalBase<Float>>
	{
		[[nodiscard]]
		static JSON ToJSON(const CylindricalBase<Float>& value)
		{
			return detail::JSONObject({ { U"r", value.r }, { U"phi", value.phi }, { U"y", value.y } });
		}

		[[nodiscard]]
		static Optional<CylindricalBase<Float>> FromJSONOpt(const JSON& json)
		{
			CylindricalBase<Float> value;

			if (detail::JSONReadMembers(json, U"r", value.r, U"phi", value.phi, U"y", value.y))
			{
				return value;
			}

			return none;
		}
	};

	////////////////////////////////////////////////////////////////
	//
	//	SphericalBase
	//
	////////////////////////////////////////////////////////////////

	template <Concept::FloatingPoint Float>
	struct JSONSerializer<SphericalBase<Float>>
	{
		[[nodiscard]]
		static JSON ToJSON(const SphericalBase<Float>& value)
		{
			return detail::JSONObject({ { U"r", value.r }, { U"theta", value.theta }, { U"phi", value.phi } });
		}

		[[nodiscard]]
		static Optional<SphericalBase<Float>> FromJSONOpt(const JSON& json)
		{
			SphericalBase<Float> value;

			if (detail::JSONReadMembers(json, U"r", value.r, U"theta", value.theta, U"phi", value.phi))
			{
				return value;
			}

			return none;
		}
	};

	////////////////////////////////////////////////////////////////
	//
	//	Point
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Point>
	{
		[[nodiscard]]
		static JSON ToJSON(const Point& value);

		[[nodiscard]]
		static Optional<Point> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Vec2
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Vec2>
	{
		[[nodiscard]]
		static JSON ToJSON(const Vec2& value);

		[[nodiscard]]
		static Optional<Vec2> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Line
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Line>
	{
		[[nodiscard]]
		static JSON ToJSON(const Line& value);

		[[nodiscard]]
		static Optional<Line> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	LineString
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<LineString>
	{
		[[nodiscard]]
		static JSON ToJSON(const LineString& value);

		[[nodiscard]]
		static Optional<LineString> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Bezier2
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Bezier2>
	{
		[[nodiscard]]
		static JSON ToJSON(const Bezier2& value);

		[[nodiscard]]
		static Optional<Bezier2> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Bezier3
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Bezier3>
	{
		[[nodiscard]]
		static JSON ToJSON(const Bezier3& value);

		[[nodiscard]]
		static Optional<Bezier3> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Rect
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Rect>
	{
		[[nodiscard]]
		static JSON ToJSON(const Rect& value);

		[[nodiscard]]
		static Optional<Rect> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	RectF
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<RectF>
	{
		[[nodiscard]]
		static JSON ToJSON(const RectF& value);

		[[nodiscard]]
		static Optional<RectF> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Circle
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Circle>
	{
		[[nodiscard]]
		static JSON ToJSON(const Circle& value);

		[[nodiscard]]
		static Optional<Circle> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Ellipse
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Ellipse>
	{
		[[nodiscard]]
		static JSON ToJSON(const Ellipse& value);

		[[nodiscard]]
		static Optional<Ellipse> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	SuperEllipse
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<SuperEllipse>
	{
		[[nodiscard]]
		static JSON ToJSON(const SuperEllipse& value);

		[[nodiscard]]
		static Optional<SuperEllipse> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Triangle
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Triangle>
	{
		[[nodiscard]]
		static JSON ToJSON(const Triangle& value);

		[[nodiscard]]
		static Optional<Triangle> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Quad
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Quad>
	{
		[[nodiscard]]
		static JSON ToJSON(const Quad& value);

		[[nodiscard]]
		static Optional<Quad> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	RoundRect
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<RoundRect>
	{
		[[nodiscard]]
		static JSON ToJSON(const RoundRect& value);

		[[nodiscard]]
		static Optional<RoundRect> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	Polygon
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<Polygon>
	{
		[[nodiscard]]
		static JSON ToJSON(const Polygon& value);

		[[nodiscard]]
		static Optional<Polygon> FromJSONOpt(const JSON& json);
	};

	////////////////////////////////////////////////////////////////
	//
	//	MultiPolygon
	//
	////////////////////////////////////////////////////////////////

	template <>
	struct JSONSerializer<MultiPolygon>
	{
		[[nodiscard]]
		static JSON ToJSON(const MultiPolygon& value);

		[[nodiscard]]
		static Optional<MultiPolygon> FromJSONOpt(const JSON& json);
	};
}
