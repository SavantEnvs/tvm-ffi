// Fuzzes tvm::ffi::json::Parse (the hand-written JSON parser, incl. the UTF-8 control-character
// check) and, when the input parses, the JSON writer plus a re-parse of its own output.
#include <tvm/ffi/extra/json.h>
#include <tvm/ffi/string.h>

#include <cstddef>
#include <cstdint>

using namespace tvm::ffi;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  String err;
  json::Value v = json::Parse(String(reinterpret_cast<const char*>(data), size), &err);
  if (!err.empty()) return 0;  // parse error is the documented, non-throwing result
  String compact = json::Stringify(v);
  String pretty = json::Stringify(v, 2);
  String err2;
  (void)json::Parse(compact, &err2);
  (void)json::Parse(pretty, &err2);
  return 0;
}
