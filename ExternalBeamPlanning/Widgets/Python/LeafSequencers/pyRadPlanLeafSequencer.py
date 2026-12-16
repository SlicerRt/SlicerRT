import slicer
import vtk
import numpy as np
import logging
from LeafSequencers import *
from slicer.i18n import tr as _
from Python.PyRadPlanUtils import (prepareCt, prepareCst, prepareBeamDoseInfluence, composeBeams, addDoseVolume,
  segmentBeamLimitingDevices, loadingPyRadPlan, DOSE_INFLUENCE_MATRIX_ATTRIBUTE_PREFIX)

# Module logger, so messages can be forwarded to the log of the module
logger = logging.getLogger(__name__)

# Loggers whose output is shown in the log of the module
_FORWARDED_LOGGERS = ["pyRadPlan", "Python.PyRadPlanUtils"]

class pyRadPlanLeafSequencer(AbstractScriptedLeafSequencer):
  """ Leaf sequencing of the optimized photon fluence with pyRadPlan.
  """

  #------------------------------------------------------------------------------
  def __init__(self, scriptedLeafSequencer):
    scriptedLeafSequencer.name = 'pyRadPlan'
    # pyRadPlan has no sequencers for ions yet
    scriptedLeafSequencer.supportedRadiationModes = ["photons"]
    AbstractScriptedLeafSequencer.__init__(self, scriptedLeafSequencer)
    # Algorithm list filled from pyRadPlan (see updatePlanParameters)
    self._optionsUpdated = False
    self._defineParameters()

  #------------------------------------------------------------------------------
  def _defineParameters(self):
    """
    Settings shown in the module. The algorithm list is filled from pyRadPlan when the settings
    are first shown (see updatePlanParameters).
    """
    sequencer = self.scriptedLeafSequencer
    self._addAlgorithmParameter(["engel", "siochi", "xia"])
    sequencer.addPlanParameterSpinBox("num_of_levels", _("Intensity levels:"),
      _("Number of intensity levels the fluence of each beam is stratified into before sequencing. "
        "More levels follow the optimized fluence more closely, with more segments."),
      1, 100, 5, 1, 0)
    sequencer.addPlanParameterComboBox("xia_mode", _("Xia mode:"),
      _("Technique of the Xia algorithm."),
      ["reducing_levels", "sliding_window"], "reducing_levels")
    sequencer.setPlanParameterVisibility("xia_mode", "algorithm", ["xia"])
    # The Generic machine of pyRadPlan has no MLC, so the leaf width is a setting
    sequencer.addPlanParameterSpinBox("leaf_width", _("Leaf width (mm):"),
      _("Width of the MLC leaves at the isocenter. Must be at least the bixel width of the dose influence matrix. "
        "Wider leaves than bixels follow the optimized fluence less closely."),
      1, 50, 5, 0.5, 1)

  #------------------------------------------------------------------------------
  def updatePlanParameters(self, planNode):
    """
    Fill the algorithm list from the installed pyRadPlan, once per session.
    Returns True if the settings changed.
    """
    if self._optionsUpdated:
      return False
    # Importing pyRadPlan's sequencing takes a few seconds, so only when sequencing is possible
    if not planNode.GetInversePlanFlag():
      return False
    try:
      with loadingPyRadPlan("pyRadPlan.sequencing.sequencer"):
        from pyRadPlan.sequencing.sequencer import get_available_sequencers
    except ImportError:
      return False  # pyRadPlan is not installed
    self._addAlgorithmParameter(list(get_available_sequencers("photons")))
    self._optionsUpdated = True
    return True

  #------------------------------------------------------------------------------
  def _addAlgorithmParameter(self, algorithms):
    """
    Algorithm setting. The default is the first algorithm, as in pyRadPlan.
    Defining it again replaces it in place.
    """
    self.scriptedLeafSequencer.addPlanParameterComboBox("algorithm", _("Algorithm:"),
      _("Leaf sequencing algorithm of pyRadPlan."),
      algorithms, algorithms[0])

  #------------------------------------------------------------------------------
  def sequencingUnavailableReason(self, planNode):
    """
    Requirements of pyRadPlan in addition to the optimized fluence. Empty if they are met.
    """
    import importlib.util
    if importlib.util.find_spec("pyRadPlan") is None:
      return _("pyRadPlan is not installed")
    # pyRadPlan sequences in its beam's eye view, which does not rotate with the collimator
    rotatedBeams = [beamNode.GetName() for beamNode in _planBeams(planNode) if beamNode.GetCollimatorAngle() != 0.0]
    if rotatedBeams:
      return _("Leaf sequencing needs collimator angle 0. Set it for beams: {beams}").format(beams=", ".join(rotatedBeams))

    # pyRadPlan cannot resolve leaves narrower than the bixels of the dose influence matrix
    leafWidth = self.scriptedLeafSequencer.doublePlanParameter(planNode, "leaf_width")
    bixelWidthName = DOSE_INFLUENCE_MATRIX_ATTRIBUTE_PREFIX + "bixel_width"
    bixelWidths = [float(beamNode.GetAttribute(bixelWidthName)) for beamNode in _planBeams(planNode)
      if beamNode.GetAttribute(bixelWidthName) is not None]
    if bixelWidths:
      bixelWidth = max(bixelWidths)
      if leafWidth < bixelWidth and not np.isclose(leafWidth, bixelWidth):
        return _("The leaf width ({leafWidth:g} mm) is smaller than the bixel width of the dose influence matrix "
          "({bixelWidth:g} mm). Set a leaf width of at least {bixelWidth:g} mm.").format(
          leafWidth=leafWidth, bixelWidth=bixelWidth)
    return ""

  #------------------------------------------------------------------------------
  def sequencePlanUsingSequencer(self, planNode):
    with self.forwardLogging(_FORWARDED_LOGGERS):
      try:
        return self._sequencePlan(planNode)
      except Exception as e:
        # Traceback goes to the log of the module and the error log
        logger.exception("pyRadPlan leaf sequencing failed")
        return f"pyRadPlan leaf sequencing failed: {e}"

  #------------------------------------------------------------------------------
  def _sequencePlan(self, planNode):
    """
    Sequence the optimized fluence into step-and-shoot segments and add them as beams of a new plan.
    """
    from pyRadPlan.result import PlanResult
    from pyRadPlan.sequencing.sequencer import get_available_sequencers

    # Beam geometry and dose influence data of each beam, in the order of the fluence
    beamNodes = _planBeams(planNode)
    # CT and structures are the same for all beams of the plan
    self.progressInfo("prepare CT and structures")
    ct = prepareCt(beamNodes[0])
    cst = prepareCst(beamNodes[0], ct)
    stfList, dijList, fluenceList = [], [], []
    for beamIndex, beamNode in enumerate(beamNodes):
      self.progressInfo(f"prepare beams ({beamIndex + 1}/{len(beamNodes)})")
      pln, stf, dij = prepareBeamDoseInfluence(beamNode, ct, cst)
      fluence = np.asarray(beamNode.GetOptimizedFluence(), dtype=float)
      if len(fluence) != stf.total_number_of_bixels:
        raise ValueError(f"The optimized fluence of beam '{beamNode.GetName()}' has {len(fluence)} bixel weights, "
          f"but the beam has {stf.total_number_of_bixels} bixels with the current settings. "
          "Calculate the dose influence matrix and optimize again.")
      stfList.append(stf)
      dijList.append(dij)
      fluenceList.append(fluence)
    stf, dij = composeBeams(stfList, dijList)
    if dij is None:
      logger.info("Not all beams have a dose influence matrix, so the dose of the sequenced fluence is not calculated")

    sequencer = self.scriptedLeafSequencer
    algorithm = sequencer.planParameter(planNode, "algorithm")
    availableSequencers = get_available_sequencers("photons")
    if algorithm not in availableSequencers:
      raise ValueError(f"Algorithm '{algorithm}' is not available (available: {list(availableSequencers)})")
    # The pyRadPlan sequencer reads the MLC of the machine from the plan, the settings are set directly
    pyRadPlanSequencer = availableSequencers[algorithm](pln)
    pyRadPlanSequencer.num_of_levels = sequencer.integerPlanParameter(planNode, "num_of_levels")
    if algorithm == "xia":
      pyRadPlanSequencer.mode = sequencer.planParameter(planNode, "xia_mode")
    # Replaces the MLC of the machine, if it has one
    pyRadPlanSequencer.leaf_width = sequencer.doublePlanParameter(planNode, "leaf_width")
    logger.info(f"Leaf sequencing with '{algorithm}', {pyRadPlanSequencer.num_of_levels} intensity levels, "
      f"{pyRadPlanSequencer.leaf_width:g} mm leaves")

    self.progressInfo("sequence")
    result = pyRadPlanSequencer.sequence(PlanResult(fluence=np.concatenate(fluenceList)), stf, dij)
    segmentCounts = [beamSequence.num_of_segments for beamSequence in result.sequence.beams]
    logger.info(f"Leaf sequencing finished: {sum(segmentCounts)} segments "
      f"({', '.join(f'{beamNode.GetName()}: {count}' for beamNode, count in zip(beamNodes, segmentCounts))})")

    self.progressInfo("create segments")
    # Named after the optimizer of the fluence and the settings, so the sequenced plans can be told apart
    optimizers = {beamNode.GetAttribute("OptimizedFluence.Optimizer") for beamNode in beamNodes}
    optimizerName = optimizers.pop() if len(optimizers) == 1 else None
    sequencedPlanName = (f"{planNode.GetName()}_{(optimizerName or '').replace(' ', '')}Sequenced_"
      f"{algorithm}_{pyRadPlanSequencer.num_of_levels}levels_{pyRadPlanSequencer.leaf_width:g}mmLeaves")
    sequencedPlanNode = _createSequencedPlan(planNode, beamNodes, result.sequence, sequencedPlanName)
    logger.info(f"Segments added as beams of plan '{sequencedPlanNode.GetName()}'")

    # The segments have the angles of the original beams, so only the segments are shown
    for beamNode in beamNodes:
      beamNode.SetDisplayVisibility(False)
    logger.info(f"Beams of plan '{planNode.GetName()}' hidden. They can be shown again in the Data module.")

    # Dose of the sequenced fluence from the dose influence matrix, to compare with the optimized dose
    if "physical_dose_sequenced" in result:
      addDoseVolume(sequencedPlanNode, f"{sequencedPlanNode.GetName()}_physicalDose",
        result["physical_dose_sequenced"].values)
    return ""


#------------------------------------------------------------------------------
def _planBeams(planNode):
  """Beam nodes of a plan."""
  beams = vtk.vtkCollection()
  planNode.GetBeams(beams)
  return [beams.GetItemAsObject(index) for index in range(beams.GetNumberOfItems())]

#------------------------------------------------------------------------------
def _createSequencedPlan(planNode, beamNodes, sequence, name):
  """
  New plan with the settings of the plan and a beam for each segment, with its jaws, MLC and weight.
  The attributes of the plan are copied, including the sequencer settings used.
  """
  scene = slicer.mrmlScene
  shNode = scene.GetSubjectHierarchyNode()
  sequencedPlanNode = scene.AddNewNodeByClass("vtkMRMLRTPlanNode", scene.GenerateUniqueName(name))
  sequencedPlanNode.CopyContent(planNode)
  for attributeName in planNode.GetAttributeNames():
    sequencedPlanNode.SetAttribute(attributeName, planNode.GetAttribute(attributeName))
  sequencedPlanNode.SetAndObserveReferenceVolumeNode(planNode.GetReferenceVolumeNode())
  sequencedPlanNode.SetAndObserveSegmentationNode(planNode.GetSegmentationNode())
  isocenter = [0.0] * 3
  planNode.GetIsocenterPosition(isocenter)
  sequencedPlanNode.SetIsocenterSpecification(slicer.vtkMRMLRTPlanNode.ArbitraryPoint)
  sequencedPlanNode.SetIsocenterPosition(isocenter)
  shNode.SetItemParent(sequencedPlanNode.GetPlanSubjectHierarchyItemID(),
    shNode.GetItemParent(shNode.GetItemByDataNode(planNode)))

  for beamNode, beamSequence in zip(beamNodes, sequence.beams):
    for segmentIndex, segment in enumerate(beamSequence.segments):
      if segment.weight <= 0.0:
        continue
      jaws, mlc = segmentBeamLimitingDevices(segment)
      segmentName = f"{beamNode.GetName()}_S{segmentIndex + 1}"
      segmentBeamNode = scene.AddNewNodeByClass("vtkMRMLRTBeamNode", segmentName)
      segmentBeamNode.CopyContent(beamNode)
      segmentBeamNode.SetName(segmentName)
      sequencedPlanNode.AddBeam(segmentBeamNode)
      segmentBeamNode.SetX1Jaw(jaws[0])
      segmentBeamNode.SetX2Jaw(jaws[1])
      segmentBeamNode.SetY1Jaw(jaws[2])
      segmentBeamNode.SetY2Jaw(jaws[3])
      segmentBeamNode.SetBeamWeight(segment.weight)
      if mlc is not None:
        tableNode = _createMultiLeafCollimatorTableNode(f"MLC{mlc['orientation']}_BoundaryAndPosition: {segmentName}", mlc)
        segmentBeamNode.SetAndObserveMultiLeafCollimatorTableNode(tableNode)
        # Under its beam in the subject hierarchy, as the DICOM import does
        shNode.SetItemParent(shNode.GetItemByDataNode(tableNode), shNode.GetItemByDataNode(segmentBeamNode))
  return sequencedPlanNode

#------------------------------------------------------------------------------
def _createMultiLeafCollimatorTableNode(name, mlc):
  """MLC table as the DICOM import creates it: leaf pair boundaries and the positions of side 1 and 2."""
  tableNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLTableNode", name)
  table = tableNode.GetTable()
  for columnName in ("Boundary", "1", "2"):
    column = vtk.vtkDoubleArray()
    column.SetName(columnName)
    table.AddColumn(column)
  boundaries, positions = mlc["boundaries"], mlc["positions"]
  table.SetNumberOfRows(len(boundaries))
  for row, boundary in enumerate(boundaries):
    table.SetValue(row, 0, vtk.vtkVariant(float(boundary)))
  for row, (side1, side2) in enumerate(positions):
    table.SetValue(row, 1, vtk.vtkVariant(float(side1)))
    table.SetValue(row, 2, vtk.vtkVariant(float(side2)))
  # The last row only holds the upper boundary of the last leaf pair
  table.SetValue(len(positions), 1, vtk.vtkVariant(0.0))
  table.SetValue(len(positions), 2, vtk.vtkVariant(0.0))
  tableNode.SetUseColumnTitleAsColumnHeader(True)
  tableNode.SetColumnDescription("Boundary", "Leaf pair boundary")
  tableNode.SetColumnDescription("1", "Leaf position on the side \"1\"")
  tableNode.SetColumnDescription("2", "Leaf position on the side \"2\"")
  return tableNode
