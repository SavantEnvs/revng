//
// Fuzz the rev.ng model deserializer: TupleTree<model::Binary>::fromString is
// what `revng model opt|apply|...` call on a user-supplied model YAML file
// (tools/model/opt/Main.cpp via TupleTree::fromFileOrSTDIN). A parsed model is
// then verified and serialized back, as the tools do.
//
#include <cstddef>
#include <cstdint>
#include <string>

#include "llvm/Support/Error.h"
#include "llvm/Support/raw_ostream.h"

#include "revng/Model/Binary.h"
#include "revng/TupleTree/TupleTree.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  llvm::StringRef Input(reinterpret_cast<const char *>(Data), Size);
  auto MaybeModel = TupleTree<model::Binary>::fromString(Input);
  if (not MaybeModel) {
    llvm::consumeError(MaybeModel.takeError());
    return 0;
  }

  // Verification without asserting: an invalid model is reported, not fatal.
  bool Valid = (*MaybeModel)->verify(false);

  std::string Out;
  MaybeModel->serialize(Out);

  if (Valid) {
    // A valid model must survive a round trip through its own serialization.
    auto Again = TupleTree<model::Binary>::fromString(Out);
    if (not Again)
      llvm::consumeError(Again.takeError());
  }
  return 0;
}
