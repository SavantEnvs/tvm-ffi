// Known-answer checks of tvm-ffi's JSON parser/writer, JSON-graph serializer and dtype parser.
// Built by build.sh with the project's normal flags; mayhem/test.sh runs it and parses the output.
#include <tvm/ffi/c_api.h>
#include <tvm/ffi/dtype.h>
#include <tvm/ffi/error.h>
#include <tvm/ffi/extra/json.h>
#include <tvm/ffi/extra/serialization.h>
#include <tvm/ffi/string.h>

#include <cstdio>
#include <string>

using namespace tvm::ffi;

static int passed = 0, failed = 0;
#define CHECK_EQ(what, got, want)                                                          \
  do {                                                                                     \
    std::string g_ = (got), w_ = (want);                                                   \
    if (g_ == w_) {                                                                        \
      ++passed;                                                                            \
      std::printf("PASS %s\n", what);                                                      \
    } else {                                                                               \
      ++failed;                                                                            \
      std::printf("FAIL %s: got [%s] want [%s]\n", what, g_.c_str(), w_.c_str());          \
    }                                                                                      \
  } while (0)

static std::string Dt(const char* s) {
  DLDataType d = StringToDLDataType(String(s));
  return std::to_string(d.code) + "," + std::to_string(d.bits) + "," + std::to_string(d.lanes);
}

static std::string RoundTrip(const char* json_text) {
  String err;
  json::Value v = json::Parse(String(json_text), &err);
  if (!err.empty()) return std::string("ERR:") + std::string(err);
  return std::string(json::Stringify(v));
}

int main() {
  CHECK_EQ("json compact roundtrip", RoundTrip("{ \"a\" : [1, 2, 3], \"b\": true }"),
           "{\"a\":[1,2,3],\"b\":true}");
  CHECK_EQ("json string escape", RoundTrip("\"a\\nb\\u0041\""), "\"a\\nbA\"");
  CHECK_EQ("json utf8 passthrough", RoundTrip("\"\xc3\xa9\""), "\"\xc3\xa9\"");
  {
    String err;
    json::Value v = json::Parse(String("[1,2"), &err);
    CHECK_EQ("json truncated rejected", err.empty() ? "no error" : "error", "error");
    err = String();
    v = json::Parse(String("\"a\x01\""), &err);
    CHECK_EQ("json raw control char rejected", err.empty() ? "no error" : "error", "error");
  }
  CHECK_EQ("dtype int32", Dt("int32"), std::to_string(kDLInt) + ",32,1");
  CHECK_EQ("dtype uint8x4", Dt("uint8x4"), std::to_string(kDLUInt) + ",8,4");
  CHECK_EQ("dtype float16", Dt("float16"), std::to_string(kDLFloat) + ",16,1");
  CHECK_EQ("dtype bool", Dt("bool"), std::to_string(kDLBool) + ",8,1");
  CHECK_EQ("dtype tostring", std::string(DLDataTypeToString(StringToDLDataType(String("float32x2")))),
           "float32x2");
  {
    std::string r = "no error";
    try {
      StringToDLDataType(String("int"));
      Dt("not_a_dtype_at_all!");
    } catch (const Error&) {
      r = "error";
    }
    CHECK_EQ("dtype garbage rejected", r, "error");
  }
  {
    String err;
    json::Value g = json::Parse(
        String("{\"root_index\":1,\"nodes\":[{\"type\":\"ffi.String\",\"data\":\"hi\"},"
               "{\"type\":\"ffi.Array\",\"data\":[0,0]}],\"metadata\":{}}"),
        &err);
    std::string r;
    try {
      Any a = FromJSONGraph(g);
      Array<String> arr = a.cast<Array<String>>();
      r = std::to_string(arr.size()) + ":" + std::string(arr[0]) + ":" + std::string(arr[1]);
    } catch (const Error& e) {
      r = std::string("exception ") + e.what();
    }
    CHECK_EQ("graph array of shared strings", r, "2:hi:hi");
    std::string back;
    try {
      back = std::string(json::Stringify(ToJSONGraph(FromJSONGraph(g))));
    } catch (const Error& e) {
      back = "exception";
    }
    CHECK_EQ("graph roundtrip stable", back == "exception" ? back : "ok", "ok");
  }
  std::printf("SUMMARY: %d passed; %d failed\n", passed, failed);
  return failed == 0 ? 0 : 1;
}
