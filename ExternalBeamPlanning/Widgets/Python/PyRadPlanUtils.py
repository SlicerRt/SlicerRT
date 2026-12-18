import numpy as np
import logging
import contextlib
import sys
import qt
import vtk
import slicer
import sitkUtils
import SimpleITK as sitk
import vtkSegmentationCorePython as vtkSegmentationCore
from slicer.i18n import tr as _

# Module logger, so messages can be forwarded to the dose calculation and optimization logs
logger = logging.getLogger(__name__)

# Prefix of the beam attributes stored with the dose influence matrix (vtkMRMLRTBeamNode::DOSE_INFLUENCE_MATRIX_ATTRIBUTE_PREFIX)
DOSE_INFLUENCE_MATRIX_ATTRIBUTE_PREFIX = "DoseInfluenceMatrix."

#------------------------------------------------------------------------------
@contextlib.contextmanager
def loadingPyRadPlan(moduleName):
  """
  Wait cursor and status bar message while a pyRadPlan module is imported for the first time,
  which can take a few seconds. Nothing is shown if it is already imported.
  """
  if moduleName in sys.modules:
    yield
    return
  # The import blocks the event loop, so the status bar is painted directly
  if slicer.util.showStatusMessage(_("Loading pyRadPlan...")):
    slicer.util.mainWindow().statusBar().repaint()
  slicer.app.setOverrideCursor(qt.Qt.WaitCursor)
  try:
    yield
  finally:
    slicer.app.restoreOverrideCursor()
    slicer.util.showStatusMessage("")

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
def _formatPosition(values):
  """Three values in mm for the log."""
  return "(" + ", ".join(f"{value:.1f}" for value in values) + ") mm"

#------------------------------------------------------------------------------
def preparePln(beamNode, ct, fromDoseInfluenceMatrix=False, useBeamFieldShape=False):
  """
  pln of a beam. With fromDoseInfluenceMatrix, the isocenter, gantry and couch angle, dose grid and dose
  engine settings are those stored with the beam's dose influence matrix, so the bixels match its columns
  even if the plan changed since. Values that differ from the plan are logged. The radiation mode must be
  the plan's. With useBeamFieldShape (photons only), the stf has a single bixel for the field of the jaws
  and MLC of the beam (see beamSequence).
  """
  from pyRadPlan.plan import create_pln

  planNode = beamNode.GetParentPlanNode()
  doseEngine = slicer.qSlicerDoseEnginePluginHandler().instance().doseEngineByName("pyRadPlan")
  if doseEngine is None:
    raise RuntimeError("The pyRadPlan dose engine is not registered. See the error log for why it could not be loaded.")
  # Settings of the plan's radiation mode
  doseEngine.self().updatePlanParameters(planNode)

  if fromDoseInfluenceMatrix:
    # Log where the plan changed since the matrix was calculated, as the values of the matrix are used
    def logDifference(name, matrixValue, planValue):
      logger.info(f"Beam '{beamNode.GetName()}': the dose influence matrix was calculated with {name} {matrixValue}, "
        f"the plan now has {planValue}. The values of the matrix are used.")

    # Value stored with the matrix. A missing one is an error, so that the current value is never used instead.
    def storedValue(name):
      value = beamNode.GetAttribute(DOSE_INFLUENCE_MATRIX_ATTRIBUTE_PREFIX + name)
      if value is None:
        raise ValueError(f"The value '{name}' of the dose influence matrix of beam '{beamNode.GetName()}' "
          "is not stored. Calculate the dose influence matrix again.")
      return value

    def setting(name):
      value = storedValue(name)
      planValue = doseEngine.planParameter(planNode, name)
      # Numbers are compared as numbers, as their text can differ (e.g. "5" and "5.0")
      try:
        isSame = np.isclose(float(value), float(planValue))
      except ValueError:
        isSame = (value == planValue)
      if not isSame:
        logDifference(name, value, planValue)
      return value

    matrixEngine = storedValue("DoseEngine")

    # pyRadPlan recreates its stf to know which bixel each matrix column is, which only matches pyRadPlan matrices.
    # TODO: Remove once the matrix stores an engine-independent description of its columns (bixels)
    if matrixEngine != "pyRadPlan":
      raise ValueError(f"The dose influence matrix of beam '{beamNode.GetName()}' was calculated with the dose engine "
        f"'{matrixEngine}'. pyRadPlan can only use matrices of the pyRadPlan dose engine.")

    # Another radiation mode makes a different plan, so the matrix cannot be used for it
    radiationMode = storedValue("RadiationMode")
    if radiationMode != planNode.GetRadiationMode():
      raise ValueError(f"The dose influence matrix of beam '{beamNode.GetName()}' was calculated for the radiation mode "
        f"'{radiationMode}', the plan now has '{planNode.GetRadiationMode()}'. Calculate the dose influence matrix again.")

    isocenter = [float(value) for value in storedValue("Isocenter").split()]
    planIsocenter = [0.0] * 3
    planNode.GetIsocenterPosition(planIsocenter)
    if not np.allclose(isocenter, planIsocenter, atol=1e-3):
      logDifference("isocenter", _formatPosition(isocenter), _formatPosition(planIsocenter))

    gantryAngle = float(storedValue("GantryAngle"))
    if not np.isclose(gantryAngle, beamNode.GetGantryAngle()):
      logDifference("gantry angle", f"{gantryAngle:g} degrees", f"{beamNode.GetGantryAngle():g} degrees")
    couchAngle = float(storedValue("CouchAngle"))
    if not np.isclose(couchAngle, beamNode.GetCouchAngle()):
      logDifference("couch angle", f"{couchAngle:g} degrees", f"{beamNode.GetCouchAngle():g} degrees")
  else:
    def setting(name):
      return doseEngine.planParameter(planNode, name)

    radiationMode = planNode.GetRadiationMode()
    isocenter = [0.0] * 3
    planNode.GetIsocenterPosition(isocenter)
    gantryAngle = beamNode.GetGantryAngle()
    couchAngle = beamNode.GetCouchAngle()

  # Isocenter from RAS to the coordinates of pyRadPlan
  ijkToRASDirections = np.eye(3)
  planNode.GetReferenceVolumeNode().GetIJKToRASDirections(ijkToRASDirections)
  isocenter = ijkToRASDirections @ np.array(isocenter)

  # Dose grid by resampling the CT grid
  if fromDoseInfluenceMatrix:
    if not np.allclose(beamNode.GetDoseGridSpacing(), planNode.GetDoseGridSpacing(), atol=1e-3):
      logDifference("dose grid spacing", _formatPosition(beamNode.GetDoseGridSpacing()),
        _formatPosition(planNode.GetDoseGridSpacing()))
    doseGrid = ct.grid.model_copy().resample(target_resolution=list(beamNode.GetDoseGridSpacing()))

    # A different grid means the CT changed since the matrix was calculated
    storedOrigin = beamNode.GetDoseGridOrigin()
    origin = [-doseGrid.origin[0], -doseGrid.origin[1], doseGrid.origin[2]]  # LPS to RAS
    if (tuple(doseGrid.dimensions) != tuple(beamNode.GetDoseGridDim())
        or not np.allclose(origin, storedOrigin, atol=1e-3)):
      raise ValueError(f"The dose grid of the dose influence matrix of beam '{beamNode.GetName()}' does not match the "
        "CT. Calculate the dose influence matrix again.")
  else:
    doseGrid = ct.grid.copy().resample(target_resolution=planNode.GetDoseGridSpacing())

  # Steering information (stf) settings, i.e. the beam geometry
  propStf = {
    "bixel_width": float(setting("bixel_width")),
    "gantry_angles": [gantryAngle],
    "couch_angles": [couchAngle],
    "iso_center": isocenter
  }
  if radiationMode in ("photons", "VHEE"):
    propStf["energy"] = float(setting("energy"))
  else:
    propStf["longitudinal_spot_spacing"] = float(setting("longitudinal_spot_spacing"))

  machineName = setting("machine")
  propDoseCalc = {"engine": setting("engine"), "dose_grid": doseGrid}

  if useBeamFieldShape:
    if radiationMode != "photons":
      raise ValueError(f"The dose of jaws and MLC is only supported for photons, not for {radiationMode}.")
    propStf["generator"] = "photonSingleBixel"
    # The single bixel is the field of the jaws and MLC, so it has no bixel width
    del propStf["bixel_width"]
    propStf["beam_sequences"] = [beamSequence(beamNode)]
    # Pixel size (mm) of the field shape
    propStf["resolution"] = 1.0
    # Sampling the low dose tail is meant for beamlets, it would leave gaps in the field
    propDoseCalc["enable_dij_sampling"] = False

    # Jaw and MLC positions are in the isocenter plane, the divergence follows the SAD of the machine
    from pyRadPlan.machines import load_from_name
    machineSad = load_from_name(radiationMode, machineName).sad
    if abs(machineSad - beamNode.GetSAD()) > 1e-3:
      logger.warning(f"The SAD of beam '{beamNode.GetName()}' ({beamNode.GetSAD():g} mm) differs from the SAD of "
        f"the pyRadPlan machine '{machineName}' ({machineSad:g} mm). The machine SAD is used.")

  # Create plan object from dictionary
  pln = {
    "radiation_mode": radiationMode,
    "machine": machineName,
    "num_of_fractions": planNode.GetNumberOfFractions(),
    "prescribed_dose": planNode.GetRxDose() * planNode.GetNumberOfFractions(),
    "dose_convention": "per_fraction",
    "prop_stf": propStf,

    # Dose calculation settings
    "prop_dose_calc": propDoseCalc,

    # Optimization settings, the solver is set by the optimizer
    "prop_opt": {},
  }

  return create_pln(pln)

#------------------------------------------------------------------------------
def planBeams(planNode):
  """Beam nodes of a plan."""
  beams = vtk.vtkCollection()
  planNode.GetBeams(beams)
  return [beams.GetItemAsObject(index) for index in range(beams.GetNumberOfItems())]

#------------------------------------------------------------------------------
def prepareBeamDoseInfluence(beamNode, ct, cst):
  """
  pln and stf of a beam, and the dij of the dose influence matrix stored on the beam (None if the beam
  has none). ct and cst are those of the plan (prepareCt, prepareCst).
  """
  from scipy.sparse import csc_matrix
  from pyRadPlan import generate_stf
  from pyRadPlan.dij import Dij

  numberOfColumns = beamNode.GetDoseInfluenceMatrixColumnCount()
  pln = preparePln(beamNode, ct, fromDoseInfluenceMatrix=(numberOfColumns > 0))
  stf = generate_stf(ct, cst, pln)

  dij = None
  if numberOfColumns > 0:
    # The bixels are generated again from the values stored with the matrix and the current target and CT,
    # which are not stored. They only match the columns if those did not change since the calculation.
    if numberOfColumns != stf.total_number_of_bixels:
      raise ValueError(f"The dose influence matrix of beam '{beamNode.GetName()}' has {numberOfColumns} bixels, but "
        f"the beam has {stf.total_number_of_bixels} bixels with the current target and CT. The target or CT changed "
        "since the dose influence matrix was calculated. Calculate it again.")
    fieldData = beamNode.GetDoseInfluenceMatrixFieldData()
    data = np.array(fieldData.GetArray('Data'), dtype=np.float32)
    indices = np.array(fieldData.GetArray('Indices'), dtype=np.int32)
    indptr = np.array(fieldData.GetArray('Indptr'), dtype=np.int32)
    doseGrid = pln.prop_dose_calc['dose_grid']
    dij = Dij(
      dose_grid=doseGrid,
      ct_grid=ct.grid,
      physical_dose=csc_matrix((data, indices, indptr), shape=(doseGrid.num_voxels, numberOfColumns)),
      num_of_beams=1,
      beam_num=stf.bixel_beam_index_map,
      ray_num=stf.bixel_ray_index_per_beam_map,
      bixel_num=stf.bixel_index_per_beam_map
    )
  return pln, stf, dij

#------------------------------------------------------------------------------
def composeBeams(stfList, dijList):
  """
  stf and dij of all beams, in the order of the lists. The dij is None if a beam has none.
  """
  from pyRadPlan.dij import compose_beam_dijs
  from pyRadPlan.stf import SteeringInformation

  if len(stfList) == 1:
    return stfList[0], dijList[0]
  beams = []
  for beamStf in stfList:
    beams.extend(beamStf.beams)
  stf = SteeringInformation(beams=beams)
  dij = compose_beam_dijs(dijList) if all(beamDij is not None for beamDij in dijList) else None
  return stf, dij

#------------------------------------------------------------------------------
def addDoseVolume(planNode, name, image):
  """Add a dose volume under the plan in the subject hierarchy."""
  shNode = slicer.mrmlScene.GetSubjectHierarchyNode()
  doseVolumeNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLScalarVolumeNode", name)
  displayNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLScalarVolumeDisplayNode")
  doseVolumeNode.SetAndObserveDisplayNodeID(displayNode.GetID())
  sitkUtils.PushVolumeToSlicer(image, doseVolumeNode)
  itemID = shNode.GetItemByDataNode(doseVolumeNode)
  shNode.SetItemParent(itemID, planNode.GetPlanSubjectHierarchyItemID())
  shNode.SetItemAttribute(itemID, 'DoseUnitName', "Gy")
  shNode.SetItemAttribute(itemID, 'DoseUnitValue', "1.0")
  doseVolumeNode.SetAttribute("DicomRtImport.DoseVolume", "1")
  shNode.RequestOwnerPluginSearch(itemID)
  shNode.ItemModified(itemID)
  displayNode.SetAndObserveColorNodeID("vtkMRMLColorTableNodeDose_ColorTable_Relative")
  displayNode.AutoWindowLevelOn()
  displayNode.SetLowerThreshold(0.05 * planNode.GetRxDose())
  displayNode.ApplyThresholdOn()
  return doseVolumeNode

#------------------------------------------------------------------------------
def beamSequence(beamNode):
  """
  pyRadPlan beam sequence of the beam: one segment of weight 1 with the jaws and MLC of the beam.
  The beam weight is applied when the beam doses are added up.
  """
  from pyRadPlan.machines import Jaw, MLC
  from pyRadPlan.result import BeamSequence

  # pyRadPlan stores the collimator angle (device_angle) but does not apply it yet
  if not np.isclose(beamNode.GetCollimatorAngle(), 0.0):
    raise ValueError(f"Beam '{beamNode.GetName()}' has the collimator angle {beamNode.GetCollimatorAngle():g} degrees. "
      "The pyRadPlan dose of jaws and MLC only supports the collimator angle 0.")

  x1, x2, y1, y2 = beamNode.GetX1Jaw(), beamNode.GetX2Jaw(), beamNode.GetY1Jaw(), beamNode.GetY2Jaw()
  if x2 <= x1 or y2 <= y1:
    raise ValueError(f"The jaws of beam '{beamNode.GetName()}' are closed.")
  # A jaw also limits the field across its axis at half the field width, so it covers the whole jaw opening
  fieldWidth = 2 * max(abs(x1), abs(x2), abs(y1), abs(y2))
  jaws = [Jaw(device_orientation="X", positions=[x1, x2], field_width=fieldWidth),
    Jaw(device_orientation="Y", positions=[y1, y2], field_width=fieldWidth)]

  mlc = None
  mlcDescription = "no MLC"
  tableNode = beamNode.GetMultiLeafCollimatorTableNode()
  if tableNode is not None:
    table = tableNode.GetTable()
    if table.GetNumberOfRows() < 2 or table.GetNumberOfColumns() != 3:
      raise ValueError(f"The MLC table '{tableNode.GetName()}' of beam '{beamNode.GetName()}' is invalid.")
    # Rows: leaf pair boundaries and the positions of side 1 and 2 (not used in the last row)
    values = np.array([[table.GetValue(row, column).ToDouble() for column in range(3)]
      for row in range(table.GetNumberOfRows())])
    boundaries = values[:, 0]
    # pyRadPlan only supports leaves of equal width
    if not np.allclose(np.diff(boundaries), boundaries[1] - boundaries[0]):
      raise ValueError(f"The MLC of beam '{beamNode.GetName()}' has leaves of different widths, which the pyRadPlan "
        "dose of jaws and MLC does not support.")
    # MLCY if the table name starts with MLCY, else MLCX, as in the beam model
    orientation = "Y" if tableNode.GetName().startswith("MLCY") else "X"
    # pyRadPlan takes the lower boundary of each leaf pair
    mlc = MLC(device_type=f"MLC{orientation}", number_of_elements=len(boundaries) - 1,
      leaf_position_boundaries=boundaries[:-1], leaf_positions=values[:-1, 1:])
    mlcDescription = f"MLC{orientation} with {len(boundaries) - 1} leaf pairs"

  logger.info(f"Field of beam '{beamNode.GetName()}': jaws X {x1:g} to {x2:g} mm, Y {y1:g} to {y2:g} mm, {mlcDescription}")
  return BeamSequence.from_shapes(None if mlc is None else [mlc], [1.0], jaws=jaws)

#------------------------------------------------------------------------------
def segmentBeamLimitingDevices(segment):
  """
  Jaws (X1, X2, Y1, Y2) and MLC (dict with orientation, N+1 leaf pair boundaries and N x 2
  positions) of a step-and-shoot segment of a pyRadPlan delivery sequence, in the beam's eye view.
  """
  state = segment.start
  mlc = None
  if state.mlc is not None and state.mlc.leaf_positions is not None:
    lowerBoundaries = np.asarray(state.mlc.leaf_position_boundaries, dtype=float)
    mlc = {
      "orientation": state.mlc.device_orientation,
      "boundaries": np.append(lowerBoundaries, lowerBoundaries[-1] + state.mlc.leaf_width),
      "positions": np.asarray(state.mlc.leaf_positions, dtype=float),
    }

  jaws = {jaw.device_orientation: [float(p) for p in jaw.positions] for jaw in state.jaws}
  if "X" not in jaws or "Y" not in jaws:
    raise ValueError(f"Segment has no X and Y jaws (jaws: {sorted(jaws)})")
  return (*jaws["X"], *jaws["Y"]), mlc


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
