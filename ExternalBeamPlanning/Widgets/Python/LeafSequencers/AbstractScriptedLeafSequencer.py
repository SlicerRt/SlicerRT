from contextlib import contextmanager
import logging
from Python.LogForwarding import forwardLogging

#
# Abstract class of python scripted leaf sequencers
#

class AbstractScriptedLeafSequencer():
  """ Abstract scripted leaf sequencers implemented in python

      USAGE:
      1. Instantiation and registration
        Instantiate leaf sequencer adaptor class from
        module (e.g. from setup function), and set python source:
        > import qSlicerExternalBeamPlanningModuleWidgetsPythonQt as LeafSequencers
        > scriptedLeafSequencer = LeafSequencers.qSlicerScriptedLeafSequencer(None)
        > scriptedLeafSequencer.setPythonSource(MyLeafSequencer.filePath)
        > scriptedLeafSequencer.self().register()
        If the sequencer name is added to the list in LeafSequencers/__init__.py
        then the above instantiation and registration steps are not necessary,
        as the ExternalBeamPlanning module does all these.

      2. Call host C++ implementation using
        > self.scriptedLeafSequencer.functionName()

      2.a. Most frequently used such methods are:
        Plan parameter get/set: planParameter, integerPlanParameter, doublePlanParameter, booleanPlanParameter, setPlanParameter
        Add plan parameters: addPlanParameterSpinBox, addPlanParameterComboBox, addPlanParameterCheckBox,
        setPlanParameterVisibility

      3. Implementation
        Implement sequencePlanUsingSequencer(planNode), which returns an error message or an
        empty string. It is only called if the beams of the plan have an optimized fluence.
        Optionally implement sequencingUnavailableReason(planNode) for further requirements,
        and updatePlanParameters(planNode) to update the settings before they are shown.

      4. Show status text next to the Sequence button and write messages to the
        optimization log of the module
        > self.progressInfo("status")
        > self.log("message")
        Python logging output of the sequencer module (and optionally of further loggers,
        e.g. pyRadPlan) can be forwarded too:
        > with self.forwardLogging():
        >   logging.getLogger(__name__).info("message")

      An example is the pyRadPlanLeafSequencer.
  """

  def __init__(self, scriptedLeafSequencer):
    self.scriptedLeafSequencer = scriptedLeafSequencer

  def progressInfo(self, info):
    self.scriptedLeafSequencer.progressInfoUpdated(info)

  def log(self, message):
    self.scriptedLeafSequencer.logMessageAdded(str(message))

  @contextmanager
  def forwardLogging(self, loggerNames=(), level=logging.INFO):
    with forwardLogging(self.log, [self.__class__.__module__] + list(loggerNames), level) as handler:
      yield handler

  def register(self):
    import qSlicerExternalBeamPlanningModuleWidgetsPythonQt
    #TODO: For some reason the instance() function cannot be called as a class function although it's static
    handler = qSlicerExternalBeamPlanningModuleWidgetsPythonQt.qSlicerLeafSequencerPluginHandler()
    handler.instance().registerLeafSequencer(self.scriptedLeafSequencer)
