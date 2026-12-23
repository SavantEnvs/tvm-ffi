// Fuzzes the dtype string parser through its C API with an exactly-sized, NOT NUL-terminated
// heap buffer (so ASan sees any read past the length), and round-trips accepted types.
#include <tvm/ffi/c_api.h>
#include <tvm/ffi/dtype.h>
#include <tvm/ffi/error.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  char* buf = static_cast<char*>(std::malloc(size ? size : 1));
  if (size) std::memcpy(buf, data, size);
  TVMFFIByteArray arr{buf, size};
  DLDataType dt;
  int rc = TVMFFIDataTypeFromString(&arr, &dt);
  std::free(buf);
  if (rc != 0) {
    // the error is parked in thread-local storage; take it and release it
    TVMFFIObjectHandle err = nullptr;
    TVMFFIErrorMoveFromRaised(&err);
    if (err != nullptr) TVMFFIObjectDecRef(err);
    return 0;
  }
  try {
    tvm::ffi::String s = tvm::ffi::DLDataTypeToString(dt);
    (void)tvm::ffi::StringToDLDataType(s);
  } catch (const tvm::ffi::Error&) {
  }
  return 0;
}
