//
// Fuzz model diffs: `revng model apply <model> <diff>` (tools/model/apply/Main.cpp) parses a
// TupleTreeDiff<model::Binary> from user YAML and applies it to a model. The base model is a fixed,
// valid model re-parsed for every input, so each input only sees its own diff.
//
#include <cstddef>
#include <cstdint>
#include <string>

#include "llvm/Support/Error.h"

#include "revng/Model/Binary.h"
#include "revng/Support/MetaAddress/YAMLTraits.h"
#include "revng/Support/YAMLTraits.h"
#include "revng/TupleTree/TupleTree.h"
#include "revng/TupleTree/TupleTreeDiff.h"

static const char *BaseModel = R"(Architecture: x86_64
DefaultABI: SystemV_x86_64
Segments:
  - StartAddress: "0x400000:Generic64"
    VirtualSize: 4096
    StartOffset: 0
    FileSize: 4096
    IsReadable: true
    IsExecutable: true
TypeDefinitions:
  - Kind: StructDefinition
    ID: 0
    Size: 8
    Fields:
      - Offset: 0
        Type:
          Kind: PrimitiveType
          PrimitiveKind: Signed
          Size: 4
  - Kind: StructDefinition
    ID: 1
    Size: 8
)";

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  llvm::StringRef Input(reinterpret_cast<const char *>(Data), Size);

  using TypeDiff = TupleTreeDiff<model::Binary>;
  auto MaybeDiff = TypeDiff::fromString(Input);
  if (not MaybeDiff) {
    llvm::consumeError(MaybeDiff.takeError());
    return 0;
  }

  auto Model = TupleTree<model::Binary>::fromString(BaseModel);
  if (not Model) {
    llvm::consumeError(Model.takeError());
    __builtin_trap(); // the embedded base model must always parse
  }

  if (auto Error = MaybeDiff->apply(*Model)) {
    llvm::consumeError(std::move(Error));
    return 0;
  }

  (*Model)->verify(false);
  std::string Out;
  Model->serialize(Out);
  return 0;
}
