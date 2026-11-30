# JSON

[JSON.hpp](../../Siv3D/include/Siv3D/JSON.hpp) defines the public contract.
`JSON` is a value type for configuration files and API payloads: objects,
arrays, strings, booleans, null, signed/unsigned 64-bit integers, double
precision numbers and binary data. It supports editing, iteration, text
formatting, file I/O, and BSON, CBOR and MessagePack conversion. Engine types
use [JSONSerialization.hpp](../../Siv3D/include/Siv3D/JSONSerialization.hpp).

## Reading application data

`Load()` and `Parse()` throw `ParseError` with the line and character of the
first error. Use `LoadResult()` or `ParseResult()` to handle failure without
exceptions; the error is a
[JSONParseErrorReason](../../Siv3D/include/Siv3D/JSONParseErrorReason.hpp).
Check `contains()` before reading an optional key from a const object: a const
subscript of a missing key throws, while a mutable subscript inserts null.

```cpp
const auto result = JSON::LoadResult(U"config.json");
if (not result)
{
    Print << result.error().format();
    return;
}
const JSON& config = *result;
if (config.isObject() && config.contains(U"title"))
{
    const String title = config[U"title"].getOr<String>(U"Untitled");
}
```

`getOpt<T>()` and `getOr<T>()` handle supported conversion failures; they are
not schema or numeric range validators. Validate application constraints before
using values as indices, sizes, identifiers, or counts. In particular, narrowing
an integer can wrap, and converting an out-of-range floating-point value to an
integer is not safe. Whole-document parse success does not validate those uses.

The parser accepts C/C++ comments and, for a duplicate key, keeps the first
position with the last value. It therefore should not be used as a strict JSON
syntax validator. The JSON interchange baseline is
[RFC 8259](https://www.rfc-editor.org/rfc/rfc8259). Integer tokens beyond the
stored integer ranges can become doubles, losing precision; extremely large
exponents fail to parse. Arbitrary precision decimal numbers require a separate
representation agreed with the data producer.

## Ownership and editing

`JSON` owns its whole tree, like `Array`. Copying a `JSON` copies the data;
subscripts, `arrayView()`, `objectView()` and iteration return references into
it. Take a reference to edit in place, and a copy to keep a value independently
of its parent:

```cpp
JSON document = JSON::Load(U"settings.json");
JSON& volume = document[U"audio"][U"volume"];   // edits document
volume = 0.5;
JSON audio = document[U"audio"];                // independent copy
```

Pass `const JSON&` to functions that read and `JSON&` to functions that edit;
both accept nested elements without copying.

References follow the usual container rules: adding or removing members or
elements of an object or array can invalidate references into it. In particular,
`object[U"new"] = object[U"old"];` can read a dangling reference when inserting
`"new"` reallocates the object; write `object[U"new"] = JSON(object[U"old"]);`.
Copy-assigning an ancestor or a descendant is safe, and so is move-assigning a
descendant to its ancestor; a moved-from `JSON` is null.

Objects iterate as `JSONMember` (`key` and `value`) in insertion order. Arrays
are traversed through `arrayView()`:

```cpp
for (auto& [key, value] : object) { ... }
for (const JSON& element : array.arrayView()) { ... }
```

## Custom types

Specialize `JSONSerializer<T>` in namespace `s3d` with a static
`ToJSON(const T&)` and at least one of `FromJSONOpt(const JSON&)` (returns
`Optional<T>`, none on mismatch) or `FromJSON(const JSON&)` (throws `Error`).
`get<T>()`, `getOpt<T>()` and `getOr<T>()` use whichever is defined; defining
`FromJSONOpt` avoids exception handling when `getOpt`/`getOr` miss. `Array`,
`std::vector`, `std::array`, `Optional` and enumerations (as integers) are
converted without a specialization. The serializers in
[SivJSONSerialization.cpp](../../Siv3D/src/Siv3D/JSONSerialization/SivJSONSerialization.cpp)
are examples.

## Representation and limits

- Objects preserve insertion order, and equality is sensitive to key order.
  Numbers compare by value across integer and floating-point representations.
- Strings are stored as `String`. Constructing from a UTF-8 string throws on
  invalid UTF-8; formatting throws on a string containing an invalid code point.
- Text output matches `nlohmann::json::dump()`. Non-finite numbers format as
  `null`. Binary data is an extension, not a JSON text type; use binary formats
  when preserving it.
- Binary values have no subtype: MessagePack extension types and BSON/CBOR
  subtypes are dropped when reading.
- `flatten()` / `unflatten()` do not preserve empty arrays and empty objects:
  they become null. Numeric object keys can also be interpreted as array indices.
- BSON requires an object root. Integers above `INT64_MAX` are written using BSON
  type 0x11, which the [BSON specification](https://bsonspec.org/spec.html)
  defines as Timestamp. Siv3D can round-trip this extension, but other consumers
  see a timestamp, not a generic unsigned integer.
- Destruction, formatting and comparison recurse once per nesting level, and
  parsing has no depth limit, so very deeply nested untrusted input can exhaust
  the stack.
- `JSONPointer.hpp` contains no usable public pointer implementation. JSON Patch,
  JSON Schema and SAX/streaming parsing are not exposed.
- The full document is held in memory. Object lookup is a linear search, so very
  wide objects and repeated lookups need workload-specific performance evaluation.

Parsing and the binary formats use the bundled nlohmann/json library inside the
implementation; it does not appear in the public headers. Pending changes that
need contract or lower-layer design decisions are tracked in
[TODO.md](../../TODO.md), including checked numeric conversion and write-error
reporting.

## Validation

[Core JSON tests](../../Test/Test_JSON.cpp) cover grammar, Unicode, escapes,
embedded NUL, error positions, numeric boundaries and equality, conversion
templates and serializer dispatch, editing, references and aliasing assignment,
iteration, file/reader failures, exact text output, text and binary round trips,
and generated nested/wide data. [Serialization tests](../../Test/Test_JSONSerialization.cpp)
cover engine geometry types. The [fixture notes](../../Test/data/json/README.md)
describe byte-sensitive file inputs.

Run the host's documented [test workflow](../development/README.md#build-and-test).
On macOS, `./macOS/run-tests.sh '--test-case=JSON*'` runs the focused checks;
`./macOS/run-tests.sh` runs the full suite. These tests do not establish unlimited
input depth/size support or power-loss-safe disk persistence.
