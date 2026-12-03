add_lldb_library(lldbPluginUnwindAssemblyAlm PLUGIN
  UnwindAssemblyAlm.cpp

  LINK_COMPONENTS
    Support
    TargetParser
  LINK_LIBS
    lldbCore
    lldbSymbol
    lldbTarget
    lldbUtility
  )
