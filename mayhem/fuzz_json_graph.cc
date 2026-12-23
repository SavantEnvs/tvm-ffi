// Fuzzes json::Parse followed by serialization::FromJSONGraph (object-graph deserializer), then
// ToJSONGraph / StructuralHash / StructuralEqual on whatever object graph it rebuilt.
#include <tvm/ffi/any.h>
#include <tvm/ffi/error.h>
#include <tvm/ffi/extra/json.h>
#include <tvm/ffi/extra/serialization.h>
#include <tvm/ffi/extra/structural_equal.h>
#include <tvm/ffi/extra/structural_hash.h>
#include <tvm/ffi/string.h>

#include <cstddef>
#include <cstdint>

using namespace tvm::ffi;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  String err;
  json::Value v = json::Parse(String(reinterpret_cast<const char*>(data), size), &err);
  if (!err.empty()) return 0;
  try {
    Any obj = FromJSONGraph(v);
    json::Value back = ToJSONGraph(obj);
    (void)StructuralHash::Hash(obj);
    (void)StructuralEqual::Equal(obj, obj);
    (void)back;
  } catch (const Error&) {
    // FromJSONGraph reports malformed graphs by throwing ffi::Error
  }
  return 0;
}
