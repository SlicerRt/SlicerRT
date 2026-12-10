import numpy as np
import logging
import slicer
import sitkUtils
import SimpleITK as sitk
import vtkSegmentationCorePython as vtkSegmentationCore

# Module logger, so messages can be forwarded to the dose calculation and optimization logs
logger = logging.getLogger(__name__)

#------------------------------------------------------------------------------
class BodySegmentCreationCanceled(Exception):
  """Raised when the user declines creating the missing body segment."""
  pass

#------------------------------------------------------------------------------
def prepareCt(beamNode):
  from pyRadPlan.ct import create_ct

  # Get sitk image from Slicer
  planNode = beamNode.GetParentPlanNode()
  referenceVolumeNode = planNode.GetReferenceVolumeNode()
  image = sitkUtils.PullVolumeFromSlicer(referenceVolumeNode)

  # Create ct object from sitk image
  return create_ct(cube_hu=image)

#------------------------------------------------------------------------------
def prepareCst(beamNode, ct, needBody=False):
  from pyRadPlan.cst import StructureSet, create_voi, validate_cst

  # Get segmentations from Slicer
  planNode = beamNode.GetParentPlanNode()
  referenceVolumeNode = planNode.GetReferenceVolumeNode()
  segmentationNode = planNode.GetSegmentationNode()
  segmentation = segmentationNode.GetSegmentation()

  if not planNode.GetTargetSegmentIDs():
    raise ValueError("No target segments selected in plan node. Please select target segments and try again.")
  if planNode.GetBodySegmentID() in planNode.GetTargetSegmentIDs():
    raise ValueError("Body segment is also a target segment. Please select a different target segment or body segment and try again.")

  # Get arrays for all segments in segmentation node (convert to binary labelmap if necessary)
  segmentArrays = getSegmentArrays(segmentationNode, referenceVolumeNode)

  # Create VOI objects from segments
  vois = []
  for id in segmentation.GetSegmentIDs():
    segmentArray = segmentArrays[id]['array']
    segmentName = segmentArrays[id]['name']
    voiType = 'OAR'
    if id == planNode.GetBodySegmentID():
      voiType = 'EXTERNAL'
    if id in planNode.GetTargetSegmentIDs():
      voiType = 'TARGET'
    voi = create_voi(voi_type=voiType, name=segmentName, ct_image=ct, mask=segmentArray)
    vois.append(voi)

  # Create cst object from VOIs and ct
  cst = StructureSet(vois=vois, ct_image=ct)

  if needBody:
    createAndLoadBodySegment(planNode, cst)
  elif not planNode.GetBodySegmentID():
    # Without body, the beam geometry may not match the dose influence matrix
    raise ValueError("No body segment selected. Select the body segment used for the dose influence matrix "
      "calculation, or recalculate it.")

  return validate_cst(cst)

#------------------------------------------------------------------------------
def preparePln(beamNode, ct, doseGridFromBeamNode=False):
  from pyRadPlan.plan import create_pln
  
  # Get isocenter position in RAS coordinates from Slicer
  planNode = beamNode.GetParentPlanNode()
  referenceVolumeNode = planNode.GetReferenceVolumeNode()
  ijkToRASDirections = np.eye(3)
  referenceVolumeNode.GetIJKToRASDirections(ijkToRASDirections)
  isocenter = [0]*3
  planNode.GetIsocenterPosition(isocenter)
  isocenter = ijkToRASDirections @ np.array(isocenter)

  # Get dose grid by resampling ct grid to resolution defined in beamNode or planNode
  if doseGridFromBeamNode:
    # Get dose grid specs saved in beamNode (corresponding to saved dose influence matrix)
    doseGridSpacing = beamNode.GetDoseGridSpacing()
    doseGridDimensions = beamNode.GetDoseGridDim()
    # Check if dose influence matrix is available in beamNode
    if beamNode.GetDoseInfluenceMatrixFieldData() is None:
      logger.warning("No dose influence matrix found in beamNode. Using planNode's dose grid spacing.")
      doseGridSpacing = planNode.GetDoseGridSpacing()
    # Check if dose grid spacing was set in beamNode (default: {-1, -1, -1})
    if doseGridSpacing[0] < 0 or doseGridSpacing[1] < 0 or doseGridSpacing[2] < 0 :
      logger.warning("Dose grid spacing in beamNode is invalid. Using planNode's dose grid spacing.")
      doseGridSpacing = planNode.GetDoseGridSpacing()
    doseGrid = ct.grid.model_copy().resample(target_resolution=doseGridSpacing)
    # Set new dose grid spacing in planNode if necessary
    if doseGridSpacing != planNode.GetDoseGridSpacing():
      planNode.SetDoseGridSpacing(doseGridSpacing)
    # Check if dose grid dimensions match for doseGrid dimensions in beamNode
    if (doseGrid.dimensions != doseGridDimensions):
      logger.warning("Dose grid dimensions in beamNode do not match the calculated dose grid dimensions.")
  else:
    doseGrid = ct.grid.copy().resample(target_resolution=planNode.GetDoseGridSpacing())

  # Settings of the pyRadPlan dose engine. Also used by the optimizer, as they define the bixels
  # of the dose influence matrix.
  doseEngine = slicer.qSlicerDoseEnginePluginHandler().instance().doseEngineByName("pyRadPlan")
  if doseEngine is None:
    raise RuntimeError("The pyRadPlan dose engine is not registered. See the error log for why it could not be loaded.")
  doseEngine.self().updatePlanParameters(planNode)
  radiationMode = planNode.GetRadiationMode()

  # Steering information (stf) settings, i.e. the beam geometry
  propStf = {
    "bixel_width": doseEngine.doublePlanParameter(planNode, "bixel_width"),
    "gantry_angles": [beamNode.GetGantryAngle()],
    "couch_angles": [beamNode.GetCouchAngle()],
    "iso_center": isocenter
  }
  if radiationMode in ("photons", "VHEE"):
    propStf["energy"] = doseEngine.doublePlanParameter(planNode, "energy")
  else:
    propStf["longitudinal_spot_spacing"] = doseEngine.doublePlanParameter(planNode, "longitudinal_spot_spacing")

  # Create plan object from dictionary
  pln = {
    "radiation_mode": radiationMode,
    "machine": doseEngine.planParameter(planNode, "machine"),
    "num_of_fractions": planNode.GetNumberOfFractions(),
    "prescribed_dose": planNode.GetRxDose() * planNode.GetNumberOfFractions(),
    "dose_convention": "per_fraction",
    "prop_stf": propStf,

    # Dose calculation settings
    "prop_dose_calc": {"engine": doseEngine.planParameter(planNode, "engine"), "dose_grid": doseGrid},

    # Optimization settings, the solver is set by the optimizer
    "prop_opt": {},
  }

  return create_pln(pln)


#------------------------------------------------------------------------------
# HELPERS
#------------------------------------------------------------------------------

#------------------------------------------------------------------------------
def getSegmentArrays(segmentationNode, referenceVolumeNode):
  """
  Extract binary labelmap arrays from all segments in a segmentation node.
  Converts segments to binary labelmap representation if necessary.
  
  Args:
    segmentationNode: Slicer segmentation node containing segments
    referenceVolumeNode: Reference volume node for array orientation
    
  Returns:
    Dictionary mapping segment IDs to their arrays and names
  """
  segmentation = segmentationNode.GetSegmentation()
  if segmentation.GetNumberOfSegments() == 0:
    raise ValueError(f"Segmentation '{segmentationNode.GetName()}' contains no segments")

  PLANAR_CONTOUR = vtkSegmentationCore.vtkSegmentationConverter.GetSegmentationPlanarContourRepresentationName()
  RIBBON_MODEL   = "Ribbon model"
  LABELMAP       = vtkSegmentationCore.vtkSegmentationConverter.GetSegmentationBinaryLabelmapRepresentationName()

  if not segmentation.ContainsRepresentation(LABELMAP):
    logger.info(f"Converting segmentation '{segmentationNode.GetName()}' to binary labelmap")

    # Convert planar contours via ribbon model, the default path via closed surface is much slower
    if segmentation.GetSourceRepresentationName() == PLANAR_CONTOUR:
      if not segmentation.CreateRepresentation(RIBBON_MODEL):
        raise RuntimeError(f"Failed to convert segmentation '{segmentationNode.GetName()}' to ribbon model. "
          "Convert it to binary labelmap in the Segmentations module.")

    # Uses the cheapest path from any existing representation
    if not segmentation.CreateRepresentation(LABELMAP):
      raise RuntimeError(f"Failed to convert segmentation '{segmentationNode.GetName()}' to binary labelmap")

  segmentArrays = {}
  for id in segmentation.GetSegmentIDs():
    segmentArray = slicer.util.arrayFromSegmentBinaryLabelmap(segmentationNode, id, referenceVolumeNode)
    segmentName = segmentation.GetSegment(id).GetName()
    segmentArrays[id] = {
        'array': np.uint8(segmentArray),
        'name': segmentName
    }
  return segmentArrays


#------------------------------------------------------------------------------
def addSegmentFromSitkMask(segmentationNode, mask, segmentName):
  """
  Add a binary SimpleITK mask as new segment, converted to the source representation of the segmentation.

  Returns:
    ID of the new segment
  """
  labelmapVolumeNode = sitkUtils.PushVolumeToSlicer(
    sitk.Cast(mask, sitk.sitkUInt8), name="__tempMask__", className="vtkMRMLLabelMapVolumeNode")
  tempSegmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode", "__tempSegmentation__")
  try:
    # Import into an empty segmentation, as import needs a labelmap source representation
    if not slicer.modules.segmentations.logic().ImportLabelmapToSegmentationNode(labelmapVolumeNode, tempSegmentationNode):
      raise RuntimeError(f"Failed to import segment '{segmentName}'")
    tempSegmentation = tempSegmentationNode.GetSegmentation()
    tempSegmentID = tempSegmentation.GetNthSegmentID(0)
    tempSegmentation.GetSegment(tempSegmentID).SetName(segmentName)

    # Copying converts the segment to the source representation of the target segmentation
    segmentation = segmentationNode.GetSegmentation()
    segmentIDsBefore = set(segmentation.GetSegmentIDs())
    if not segmentation.CopySegmentFromSegmentation(tempSegmentation, tempSegmentID):
      raise RuntimeError(f"Failed to add segment '{segmentName}' to segmentation '{segmentationNode.GetName()}'")
    newSegmentID = (set(segmentation.GetSegmentIDs()) - segmentIDsBefore).pop()
  finally:
    slicer.mrmlScene.RemoveNode(labelmapVolumeNode)
    slicer.mrmlScene.RemoveNode(tempSegmentationNode)
  return newSegmentID

#------------------------------------------------------------------------------
def createAndLoadBodySegment(planNode, cst):
  """
  If no body segment is selected, ask the user and create it with pyRadPlan's cst.create_body_seg,
  which thresholds the CT at -200 HU, keeps the largest connected region and fills internal air
  (e.g. lungs). The body is added to the cst and the plan segmentation and selected in the plan node.

  Args:
    planNode: Slicer plan node to access body segment ID and segmentation node
    cst: StructureSet object containing VOIs, the body VOI is added to it

  Raises:
    BodySegmentCreationCanceled: if the user declines, since without a body segment pyRadPlan
      uses the union of all segments as patient outline (no dose outside, wrong ion ranges)
  """
  segmentationNode = planNode.GetSegmentationNode()
  segmentation = segmentationNode.GetSegmentation()

  bodySegmentID = planNode.GetBodySegmentID()
  if bodySegmentID:
    logger.info(f"Using body segment '{segmentation.GetSegment(bodySegmentID).GetName()}'")
    return

  # Use a name that is not taken yet
  segmentNames = [segmentation.GetSegment(id).GetName() for id in segmentation.GetSegmentIDs()]
  bodySegmentName = 'BODY'
  i = 1
  while bodySegmentName in segmentNames:
    bodySegmentName = f'BODY{i}'
    i += 1

  # The body is created as labelmap. If it cannot be converted to the source representation
  # (e.g. planar contours from DICOM RTSTRUCT), the segmentation has to switch to labelmap.
  LABELMAP = vtkSegmentationCore.vtkSegmentationConverter.GetSegmentationBinaryLabelmapRepresentationName()
  sourceRepresentation = segmentation.GetSourceRepresentationName()
  switchToLabelmap = False
  if sourceRepresentation != LABELMAP:
    paths = vtkSegmentationCore.vtkSegmentationConversionPaths()
    vtkSegmentationCore.vtkSegmentationConverter().GetPossibleConversions(LABELMAP, sourceRepresentation, paths)
    switchToLabelmap = paths.GetNumberOfPaths() == 0

  msg = ("No body segment is selected in the plan.\n\n"
    f"Create a body segment named '{bodySegmentName}' from the CT?")
  if switchToLabelmap:
    msg += (f"\n\nThe segmentation is stored as {sourceRepresentation.lower()}. To add the body segment, it is "
      f"converted to binary labelmap and the {sourceRepresentation.lower()} representation is removed, as when "
      "editing it in Segment Editor.")
  if not slicer.util.confirmOkCancelDisplay(msg):
    raise BodySegmentCreationCanceled(
      "No body segment selected. Select a body segment in the plan or allow creating one automatically.")

  logger.info(f"Creating body segment '{bodySegmentName}' from the CT")
  cst.create_body_seg(voi_type="EXTERNAL", name=bodySegmentName)
  bodyMask = next(voi.mask for voi in cst.vois if voi.name == bodySegmentName)

  if switchToLabelmap:
    logger.info(f"Converting segmentation '{segmentationNode.GetName()}' from {sourceRepresentation.lower()} to binary labelmap")
    if not segmentationNode.CreateBinaryLabelmapRepresentation():
      raise RuntimeError(f"Failed to convert segmentation '{segmentationNode.GetName()}' to binary labelmap")
    segmentation.SetSourceRepresentationName(LABELMAP)

  newSegmentID = addSegmentFromSitkMask(segmentationNode, bodyMask, bodySegmentName)
  planNode.SetBodySegmentID(newSegmentID)
  if segmentationNode.GetDisplayNode():
    segmentationNode.GetDisplayNode().SetSegmentOpacity3D(newSegmentID, 0.2)
  logger.info(f"Body segment '{bodySegmentName}' added to segmentation '{segmentationNode.GetName()}'")


#------------------------------------------------------------------------------
class PyRadPlanProgressLogger:
  """
  Observer for pyRadPlan progress reports (pyRadPlan.core.observe_reports) that logs the progress
  of nested levels in steps of stepPercent, e.g. "Beam 1/2, Ray 120/400 (30%)".
  """

  def __init__(self, log, stepPercent=10, flush=None):
    self.log = log
    self.stepPercent = stepPercent
    self.flush = flush
    self._lastLoggedPercent = {}

  def __call__(self, report):
    from pyRadPlan.core import ProgressReport

    if isinstance(report, ProgressReport) and report.leaf is not None:
      leaf = report.leaf
      outerLevels = report.levels[:-1]
      fraction = leaf.fraction
      if fraction is not None:
        percent = int(fraction * 100) // self.stepPercent * self.stepPercent
        # Separate bookkeeping for each run of the inner level (e.g. rays of each beam)
        key = tuple((level.name, level.current) for level in outerLevels) + (leaf.name,)
        if self._lastLoggedPercent.get(key) != percent:
          self._lastLoggedPercent[key] = percent
          prefix = "".join(
            f"{level.name} {min(level.current + 1, level.total) if level.total else level.current + 1}/{level.total or '?'}, "
            for level in outerLevels)
          self.log(f"{prefix}{leaf.name} {leaf.current}/{leaf.total} ({percent}%)")

    # Forward log messages queued by worker threads
    if self.flush is not None:
      self.flush()


#------------------------------------------------------------------------------
def createComputeControl(scriptedObject):
  """
  Create a pyRadPlan ComputeControl that requests a stop when cancelling is requested for the given
  scripted dose engine or optimizer. Use it with pyRadPlan.core.observe_control: pyRadPlan then
  checks it at its progress steps and solver iterations.
  """
  import threading
  from pyRadPlan.core import ComputeControl

  class SlicerComputeControl(ComputeControl):
    @property
    def stop_requested(self):
      # The cancel request is set from the GUI, which runs in the main thread
      if threading.current_thread() is threading.main_thread() and scriptedObject.isCancelRequested():
        return True
      return super().stop_requested

  return SlicerComputeControl()
