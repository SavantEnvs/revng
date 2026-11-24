//
// Fuzz revng's debug-info importers: the DWARF importer (lib/Model/Importer/DebugInfo/DwarfImporter.cpp,
// DwarfToModelConverter.cpp) and the PDB importer (PDBImporter.cpp, PDBImporterImpl.cpp,
// PDBTypeResolver.cpp), on a file the user names, so nothing is looked up on the host filesystem.
//  - An ELF file goes to DwarfImporter::import, as `revng model import debug-info <file>` does
//    (tools/model/import/debug-info/Main.cpp).
//  - A PDB goes to PDBImporter::importPDB the way `revng model import binary <pe> --use-pdb <pdb>` does
//    (lib/Model/Importer/Binary/PECOFFImporter.cpp): onto the model of an x86-64 PE32+ image
//    (Architecture, DefaultABI and DefaultPrototype set as importPECOFF sets them) with the generic
//    ImageBase 0x140000000. The `import debug-info` tool's own PDB branches pass MetaAddress::invalid()
//    or a fromPC() address as ImageBase, and BinaryImporterHelper::toPC asserts on both for the first
//    procedure in any PDB, so they would only ever report that one tool bug.
// Other formats are rejected, as the tool rejects them. The entry points take a path, so each input is
// written to one scratch file under $TMPDIR first.
//
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "llvm/BinaryFormat/Magic.h"
#include "llvm/Object/ELFObjectFile.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/Error.h"

#include "revng/ABI/DefaultFunctionPrototype.h"
#include "revng/Model/Architecture.h"
#include "revng/Model/Binary.h"
#include "revng/Model/Importer/Binary/Options.h"
#include "revng/Model/Importer/DebugInfo/DwarfImporter.h"
#include "revng/Model/Importer/DebugInfo/PDBImporter.h"
#include "revng/Support/MetaAddress.h"
#include "revng/TupleTree/TupleTree.h"

using namespace llvm;

static std::string ScratchPath;

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
  const char *Dir = getenv("TMPDIR");
  std::string Template = std::string(Dir and *Dir ? Dir : "/tmp") + "/debuginfo-XXXXXX";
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

  // The tool's defaults (--debug-info, --base-address): the cl::opt values are never changed here.
  const ImporterOptions &Options = importerOptions();
  TupleTree<model::Binary> Model;

  auto MaybeBinary = object::createBinary(ScratchPath);
  object::ObjectFile *ObjectFile = nullptr;
  if (MaybeBinary)
    ObjectFile = dyn_cast<object::ObjectFile>(MaybeBinary->getBinary());
  else
    consumeError(MaybeBinary.takeError());

  file_magic FileType;
  if (identify_magic(ScratchPath, FileType))
    return 0;

  if (dyn_cast_or_null<object::ELFObjectFileBase>(ObjectFile)) {
    DwarfImporter Importer(Model, std::nullopt);
    Importer.import(ScratchPath, Options);
  } else if (FileType == file_magic::pdb) {
    constexpr auto Arch = model::Architecture::x86_64;
    Model->Architecture() = Arch;
    Model->DefaultABI() = *model::ABI::getDefaultForPECOFF(Arch);
    Model->DefaultPrototype() = abi::registerDefaultFunctionPrototype(*Model);
    PDBImporter Importer(Model, MetaAddress::fromGeneric(Arch, 0x140000000), std::nullopt);
    Importer.importPDB(ScratchPath, Options);
  } else {
    return -1;
  }

  std::string Out;
  Model.serialize(Out);
  return 0;
}
