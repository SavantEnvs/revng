//
// Fuzz the Windows API-set schema parser: `parseWindowsApiSetSchemaFromDLL`
// (include/revng/Support/WindowsApiSetSchemaParser.h, lib/Support/WindowsApiSetSchemaParser.cpp)
// opens a DLL (apisetschema.dll), finds its `.apiset` section and parses the v2/v4/v6 schema in it.
// The entry point takes a path, so each input is written to a scratch file under $TMPDIR first.
//
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "revng/Support/WindowsApiSetSchemaParser.h"

static std::string ScratchPath;

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
  const char *Dir = getenv("TMPDIR");
  std::string Template = std::string(Dir and *Dir ? Dir : "/tmp") + "/apiset-XXXXXX";
  int Fd = mkstemp(Template.data());
  if (Fd < 0)
    abort();
  close(Fd);
  ScratchPath = Template;
  atexit([] { unlink(ScratchPath.c_str()); });
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  if (ScratchPath.empty())
    LLVMFuzzerInitialize(nullptr, nullptr);
  FILE *F = fopen(ScratchPath.c_str(), "wb");
  if (F == nullptr)
    abort();
  if (Size != 0 and fwrite(Data, 1, Size, F) != Size)
    abort();
  fclose(F);

  auto Map = parseWindowsApiSetSchemaFromDLL(ScratchPath);
  (void) Map;
  return 0;
}
