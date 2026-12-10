//===-- Alm.cpp - Alm toolchain ---------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Alm SDK links a bare program with its startup and firmware layout.
// A source build with no startup installed takes them from the caller.
// -nostdlib leaves the startup and runtime to the operating system build.

#include "Alm.h"
#include "clang/Driver/CommonArgs.h"
#include "clang/Driver/Compilation.h"
#include "clang/Options/Options.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang::driver::tools;
using namespace llvm::opt;

// `-mlong-calls` makes every call load the address of its function into a
// register, so that it reaches further than the 128 KB of `call`.
void alm::getAlmTargetFeatures(const Driver &D, const ArgList &Args,
                               std::vector<llvm::StringRef> &Features) {
  if (Arg *A = Args.getLastArg(options::OPT_mlong_calls,
                               options::OPT_mno_long_calls)) {
    if (A->getOption().matches(options::OPT_mlong_calls))
      Features.push_back("+long-calls");
    else
      Features.push_back("-long-calls");
  }
}

// There is no C library. A function with the name of one of its functions
// is the program's own, and the compiler must not take it for the library's:
// `-ffreestanding`, which `-fhosted` on the command line turns off. And the
// headers of this computer's C library are not the machine's:
// `-nostdsysteminc` leaves the compiler's own headers, `stdarg.h`,
// `stddef.h`, `stdint.h` and the like, and the directories of `-I`.
//
// Each function is a section of its own, `-ffunction-sections`, which
// `-fno-function-sections` turns off. `call` reaches 128 KB, and `ld.lld`
// places the thunk that reaches further only between input sections: a call
// more than 128 KB from both ends of one long `.text` reaches none, and the
// link fails. The linker scripts take `.text.*` with `.text`.
void AlmToolChain::addClangTargetOptions(const ArgList &DriverArgs,
                                         ArgStringList &CC1Args, BoundArch,
                                         Action::OffloadKind) const {
  if (!DriverArgs.hasArg(options::OPT_ffreestanding, options::OPT_fhosted))
    CC1Args.push_back("-ffreestanding");
  CC1Args.push_back("-nostdsysteminc");
  if (!DriverArgs.hasArg(options::OPT_ffunction_sections,
                         options::OPT_fno_function_sections))
    CC1Args.push_back("-ffunction-sections");
}

Tool *AlmToolChain::buildLinker() const { return new alm::Linker(*this); }

// The linker gets the options of the command line that are its own, then
// the object files, then the runtime library: the functions that the code
// generator calls for a division, a 64-bit shift or product and a
// floating-point operation. It is an archive, and `ld.lld` takes from an
// archive only what the files before it have asked for, so it goes last.
// `-nostdlib` and `-nodefaultlibs` leave it out, as they do everywhere.
void alm::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                               const InputInfo &Output,
                               const InputInfoList &Inputs,
                               const ArgList &Args,
                               const char *LinkingOutput) const {
  const ToolChain &TC = getToolChain();
  ArgStringList CmdArgs;

  Args.addAllArgs(CmdArgs, {options::OPT_L, options::OPT_T_Group,
                            options::OPT_s, options::OPT_t, options::OPT_r,
                            options::OPT_e, options::OPT_u_Group});
  TC.AddFilePathLibArgs(Args, CmdArgs);

  // The SDK installs the startup objects beside the compiler runtime.
  llvm::SmallString<256> Dir(TC.getCompilerRTArgString(Args, "builtins"));
  llvm::sys::path::remove_filename(Dir);
  auto RuntimeFile = [&](llvm::StringRef Name) {
    llvm::SmallString<256> File(Dir);
    llvm::sys::path::append(File, Name);
    return Args.MakeArgString(File);
  };
  const char *Start = RuntimeFile("start.o");
  bool Firmware = llvm::sys::fs::exists(Start) &&
                  !Args.hasArg(options::OPT_nostdlib, options::OPT_nostartfiles,
                               options::OPT_r, options::OPT_shared);
  if (Firmware) {
    bool HasScript = Args.hasArg(options::OPT_T_Group);
    for (const Arg *A : Args.filtered(options::OPT_Wl_COMMA, options::OPT_Xlinker))
      for (llvm::StringRef Value : A->getValues())
        HasScript |= Value.starts_with("-T") || Value == "--script" ||
                     Value.starts_with("--script=");
    if (!HasScript) {
      CmdArgs.push_back("-T");
      CmdArgs.push_back(RuntimeFile("firmware.ld"));
    }
    CmdArgs.push_back(Start);
  }
  AddLinkerInputs(TC, Inputs, Args, CmdArgs, JA);
  if (Firmware && !Args.hasArg(options::OPT_nodefaultlibs))
    CmdArgs.push_back(RuntimeFile("console.o"));

  if (!Args.hasArg(options::OPT_nostdlib, options::OPT_nodefaultlibs,
                   options::OPT_r))
    CmdArgs.push_back(TC.getCompilerRTArgString(Args, "builtins"));

  CmdArgs.push_back("-o");
  CmdArgs.push_back(Output.getFilename());

  C.addCommand(std::make_unique<Command>(
      JA, *this, ResponseFileSupport::AtFileCurCP(),
      Args.MakeArgString(TC.GetLinkerPath()), CmdArgs, Inputs, Output));
}
