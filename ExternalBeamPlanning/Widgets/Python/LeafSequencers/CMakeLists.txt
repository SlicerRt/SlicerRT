#-----------------------------------------------------------------------------
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/LeafSequencers.__init__.py.in
  ${CMAKE_BINARY_DIR}/${Slicer_QTSCRIPTEDMODULES_LIB_DIR}/LeafSequencers/__init__.py
  )

#-----------------------------------------------------------------------------
set(LeafSequencers_PYTHON_SCRIPTS
  AbstractScriptedLeafSequencer
  pyRadPlanLeafSequencer
  )

set(LeafSequencers_PYTHON_RESOURCES
  )

ctkMacroCompilePythonScript(
  TARGET_NAME LeafSequencers
  SCRIPTS "${LeafSequencers_PYTHON_SCRIPTS}"
  RESOURCES "${LeafSequencers_PYTHON_RESOURCES}"
  DESTINATION_DIR ${CMAKE_BINARY_DIR}/${Slicer_QTSCRIPTEDMODULES_LIB_DIR}/LeafSequencers
  INSTALL_DIR ${Slicer_INSTALL_QTSCRIPTEDMODULES_LIB_DIR}/LeafSequencers
  )
