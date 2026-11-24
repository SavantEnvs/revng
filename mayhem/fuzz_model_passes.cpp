//
// Fuzz the model passes: `revng model opt -<pass>...` (tools/model/opt/Main.cpp) parses a user model
// YAML and runs registered model passes (DeduplicateEquivalentTypes, DeduplicateCollidingNames,
// PurgeUnnamedAndUnreachableTypes, FlattenPrimitiveTypedefs, ...) over it, then serializes it.
// Like `opt`, the passes run on any model that parses: there is no verify() precondition (one pass,
// purge-invalid-types, exists to clean up models that do not verify). The `verify` pass alone is
// skipped: it is model::verify (lib/Model/Pass/Verify.cpp), i.e. `Model->verify(true)`, which asserts
// by design on every model that does not verify.
//
#include <cstddef>
#include <cstdint>
#include <string>

#include "llvm/Support/Error.h"

#include "revng/Model/Binary.h"
#include "revng/Model/Pass/RegisterModelPass.h"
#include "revng/TupleTree/TupleTree.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  llvm::StringRef Input(reinterpret_cast<const char *>(Data), Size);
  auto MaybeModel = TupleTree<model::Binary>::fromString(Input);
  if (not MaybeModel) {
    llvm::consumeError(MaybeModel.takeError());
    return 0;
  }
  for (const auto &[Name, Description, Pass] : RegisterModelPass::values()) {
    if (Name == "verify")
      continue;
    Pass(*MaybeModel);
  }

  std::string Out;
  MaybeModel->serialize(Out);
  return 0;
}
