add_lldb_library(lldbPluginABIAlm PLUGIN
  ABIAlm.cpp

  LINK_COMPONENTS
    Support
    TargetParser
  LINK_LIBS
    lldbCore
    lldbSymbol
    lldbTarget
    lldbValueObject
  )
