//
// Fuzz revng's binary importer: `importBinary` (include/revng/Model/Importer/Binary/BinaryImporter.h)
// reads the ELF / PE-COFF / Mach-O file a user hands to revng and builds the model from it
// (lib/Model/Importer/Binary/{ELF,PECOFF,MachO}Importer.cpp). This mirrors the file-path overload in
// lib/Model/Importer/Binary/BinaryImporter.cpp (createBinary, reject universal/archive/non-object)
// on an in-memory buffer, then imports with the default options except DebugInfo=No: debug-info
// import searches the filesystem for the binary's libraries and separate debug files, which would make
// results depend on the host. The imported model is then verified and serialized.
//
#include <cstddef>
#include <cstdint>
#include <string>

#include "llvm/Object/Archive.h"
#include "llvm/Object/Binary.h"
#include "llvm/Object/MachOUniversal.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/MemoryBuffer.h"

#include "revng/Model/Binary.h"
#include "revng/Model/Importer/Binary/BinaryImporter.h"
#include "revng/Model/Importer/Binary/Options.h"
#include "revng/TupleTree/TupleTree.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  using namespace llvm;
  StringRef Bytes(reinterpret_cast<const char *>(Data), Size);
  auto BinaryOrError = object::createBinary(MemoryBufferRef(Bytes, "input"));
  if (not BinaryOrError) {
    consumeError(BinaryOrError.takeError());
    return 0;
  }
  object::Binary &Binary = **BinaryOrError;
  if (isa<object::MachOUniversalBinary>(Binary) or isa<object::Archive>(Binary)
      or not isa<object::ObjectFile>(Binary))
    return 0;

  TupleTree<model::Binary> Model;
  Model->Binaries()[0];
  auto Reference = Model->getBinaryIdentifierReference(0);
  const ImporterOptions Options{ .BaseAddress = 0x400000,
                                 .DebugInfo = DebugInfoLevel::No,
                                 .EnableRemoteDebugInfo = false };
  if (Error E = importBinary(Model,
                             cast<object::ObjectFile>(Binary),
                             "",
                             Options,
                             Reference)) {
    consumeError(std::move(E));
    return 0;
  }

  Model->verify(false);
  std::string Out;
  Model.serialize(Out);
  return 0;
}
