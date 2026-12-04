import slicer
import numpy as np
import logging
from scipy.sparse import csc_matrix
from PlanOptimizers import *
from Python.PyRadPlanUtils import prepareCt, prepareCst, preparePln, createComputeControl

# Module logger, so messages can be forwarded to the optimization log
logger = logging.getLogger(__name__)

# Loggers whose output is shown in the optimization log
_FORWARDED_LOGGERS = ["pyRadPlan", "Python.PyRadPlanUtils"]

class pyRadPlanPlanOptimizer(AbstractScriptedPlanOptimizer):
  """ pyRadPlan Optimizer for SlicerRT External Beam Planning Module.
  """

  #------------------------------------------------------------------------------
  def __init__(self, scriptedEngine):
    scriptedEngine.name = 'pyRadPlan'
    scriptedEngine.canCancel = True
    AbstractScriptedPlanOptimizer.__init__(self, scriptedEngine)
    self._logHandler = None
    self._logIterations = False

  #------------------------------------------------------------------------------
  def setAvailableObjectives(self):
    """
    Return dict: { 'Objective Name': { 'param1': {'default': value1}, 'param2': {'default': value2}, ... }, ... }
    This matches the structure your C++ expects.
    """

    from pyRadPlan.optimization.objectives import get_available_objectives
    availableObjectivesDict = {}

    for objName, objClass in get_available_objectives().items():
      objInstance = objClass()
      parameterDict = {}
      parameterNames = objInstance.parameter_names
      parameterDefaultValues = objInstance.parameters
      for i in range(len(parameterNames)):
          parameterDict[parameterNames[i]] = {
              "default": parameterDefaultValues[i],
          }
      availableObjectivesDict[objName] = parameterDict

    return availableObjectivesDict

  #------------------------------------------------------------------------------
  def optimizePlanUsingOptimizer(self, planNode, objectives, resultOptimizationVolumeNode):
    with self.forwardLogging(_FORWARDED_LOGGERS) as logHandler:
      self._logHandler = logHandler
      try:
        return self._optimizePlan(planNode, objectives, resultOptimizationVolumeNode)
      except Exception as e:
        # Traceback goes to the optimization log and the error log
        logger.exception("pyRadPlan optimization failed")
        return f"pyRadPlan optimization failed: {e}"
      finally:
        self._logHandler = None

  #------------------------------------------------------------------------------
  def _onPyRadPlanReport(self, report):
    """
    Observer for pyRadPlan progress and status reports, e.g. after each solver iteration.
    """

    from pyRadPlan.core import StatusReport, ProgressReport

    if isinstance(report, StatusReport):
      data = report.data
      if "iteration" in data:
        info = f"optimize fluence (iteration {data['iteration']}"
        if "objective" in data:
          info += f", objective {data['objective']:.4g}"
        info += ")"
        self.progressInfo(info)
        if self._logIterations:
          # The solver does not log its iterations itself (e.g. ipax), so log the reported values
          values = ", ".join(f"{key} = {value:.4g}" if isinstance(value, float) else f"{key} = {value}"
                             for key, value in data.items() if key != "iteration")
          self.log(f"Iteration {data['iteration']}: {values}")
    elif isinstance(report, ProgressReport):
      level = report.leaf
      if level is not None:
        info = level.name
        if level.total:
          info += f" ({level.current}/{level.total})"
        self.progressInfo(info)

    # Forward solver output captured by a worker thread since the last report
    if self._logHandler is not None:
      self._logHandler.flush()

  #------------------------------------------------------------------------------
  @staticmethod
  def _checkSolver(pln):
    """
    Log which solver pyRadPlan uses.
    Returns True if the solver does not log its iterations itself.
    """

    from pyRadPlan.optimization.solvers import get_available_solvers

    availableSolvers = list(get_available_solvers())
    solver = pln.prop_opt.get("solver", "ipopt")  # default solver of pyRadPlan
    solverConfig = {"name": solver} if isinstance(solver, str) else solver
    if not isinstance(solverConfig, dict):
      return True  # solver instance with unknown output

    solverName = solverConfig.get("name")
    if solverName not in availableSolvers:
      # pyRadPlan falls back to the first available solver
      fallbackSolver = availableSolvers[0] if availableSolvers else None
      logger.warning(f"Solver '{solverName}' is not available (available: {availableSolvers}). "
                     f"pyRadPlan will use '{fallbackSolver}' instead.")
      solverName = fallbackSolver
    else:
      logger.info(f"Using solver '{solverName}' (available: {availableSolvers})")

    # Only SciPy logs its iterations itself. IPOPT prints them to the console, which is not visible
    # in Slicer, and its output_mode "logging" is not used, as it can freeze Slicer on Windows.
    return solverName != "scipy"

  #------------------------------------------------------------------------------
  def _optimizePlan(self, planNode, objectives, resultOptimizationVolumeNode):
    import sitkUtils
    import SimpleITK as sitk
    from pyRadPlan import (
      generate_stf,
      fluence_optimization,
    )
    from pyRadPlan.core import observe_reports, observe_control
    from pyRadPlan.dij import Dij, compose_beam_dijs
    from pyRadPlan.optimization.objectives import get_objective


    ########################### Get objectives from Slicer objectives table ##############################
    objectivesDict = {}

    # Loop through all objectives in the Slicer objectives table
    for nodeDict in objectives:

      # Get objective node
      objectiveNode = nodeDict['ObjectiveNode']
      if not objectiveNode:
        raise ValueError("Objective node is not set. Please select an objective node in the Slicer objectives table.")

      # Get segmentation
      segmentationNode = objectiveNode.GetSegmentationNode()
      if not segmentationNode:
        raise ValueError("Segmentation node is not set for objective node. Please select a segmentation node in the Slicer objectives table.")
      segmentID = objectiveNode.GetSegmentID()
      if not segmentID:
        raise ValueError("Segment ID is not set for objective node. Please select a segment in the Slicer objectives table.")
      segmentName = segmentationNode.GetSegmentation().GetSegment(segmentID).GetName()

      # Get objective information
      objectiveInfo = {
        'objectiveName': objectiveNode.GetName(),
        'overlapPriority': objectiveNode.GetAttribute('overlapPriority'),
        'penalty': objectiveNode.GetAttribute('penalty'),
        'parameters': {name: objectiveNode.GetAttribute(name) for name in objectiveNode.GetAttributeNames() if name != 'overlapPriority' and name != 'penalty'}
      }

      # Save objectives for each segmentation
      if segmentName not in objectivesDict:
        objectivesDict[segmentName] = [objectiveInfo]
      else:
        objectivesDict[segmentName].append(objectiveInfo)

    msg = "Objectives extracted from Slicer objectives table:\n"
    for segmentName, objectivesList in objectivesDict.items():
        msg += f"  Segment: {segmentName}\n"
        for objectiveInfo in objectivesList:
            msg += f"    Objective: {objectiveInfo['objectiveName']}\n"
            msg += f"      Overlap Priority: {objectiveInfo['overlapPriority']}\n"
            msg += f"      Penalty: {objectiveInfo['penalty']}\n"
            msg += f"      Parameters: {objectiveInfo['parameters']}\n"
    logger.info(msg)

    ###################################### Get overlap priorites #########################################
    overlapPriorityDict = {}

    # Extract overlap priorities from objectivesDict (saved for each objective, but needed for each VOI)
    for voiName, objectivesList in objectivesDict.items():

      # Take first overlap priority for each VOI
      overlapPriority = objectivesList[0]['overlapPriority']
      overlapPriorityDict[voiName] = overlapPriority

      # Check if all objectives for this VOI have the same overlap priority
      for objective in objectivesList:
        if objective['overlapPriority'] != overlapPriority:
          raise ValueError(f"Overlap priorities do not match for VOI '{voiName}' in objectives table. All objectives for a VOI must have the same overlap priority.")


    ############################ Get dose influence matrices from beam nodes #############################
    self.progressInfo("get dijs")

    # Get beams in plan
    numberOfBeams = planNode.GetNumberOfBeams()
    beamNames = []
    triedBeamIndex = 0
    while (len(beamNames) < numberOfBeams):
      try:
        beam = planNode.GetBeamByNumber(triedBeamIndex)
        beamNames.append(beam.GetName())
        triedBeamIndex += 1
      except:
        triedBeamIndex += 1

    # Get dij of each beam
    dijList = []
    beamIndex = 0
    for beamName in beamNames:

      beamIndex += 1
      self.progressInfo("get dijs ("+ str(beamIndex) + "/" + str(numberOfBeams) + ")")
      if self.scriptedPlanOptimizer.isCancelRequested():
        return "Optimization stopped before the fluence optimization started (no result)"

      beamNode = planNode.GetBeamByName(beamName)
      logger.info(f"Processing beam: {beamName}")

      # Prepare the ct
      ct = prepareCt(beamNode)

      # Prepare the cst
      cst = prepareCst(beamNode, ct)

      # Prepare the plan configuration
      pln = preparePln(beamNode, ct, doseGridFromBeamNode=True)

      # Generate Steering Geometry ("stf")
      stf = generate_stf(ct, cst, pln)

      # Get Dose Influence Matrix (coo_matrix)
      fieldData = beamNode.GetDoseInfluenceMatrixFieldData()
      data = np.array(fieldData.GetArray('Data'), dtype=np.float32)
      indices = np.array(fieldData.GetArray('Indices'), dtype=np.int32)
      indptr = np.array(fieldData.GetArray('Indptr'), dtype=np.int32)

      # Convert to csc_matrix
      numOfCols = len(indptr) - 1
      numberOfVoxels = pln.prop_dose_calc['dose_grid'].num_voxels
      doseInfluenceMatrix = csc_matrix((data, indices, indptr), shape=(numberOfVoxels, numOfCols))

      # Create Dij object
      dij = Dij(
        dose_grid=pln.prop_dose_calc['dose_grid'],
        ct_grid=ct.grid,
        physical_dose=doseInfluenceMatrix,
        num_of_beams = 1,
        beam_num=stf.bixel_beam_index_map,
        ray_num=stf.bixel_ray_index_per_beam_map,
        bixel_num=stf.bixel_index_per_beam_map
      )

      dijList.append(dij)

    # Compose dij from all beams
    if len(dijList) > 1:
      dij = compose_beam_dijs(dijList)
    else:
      dij = dijList[0]


    ########################### Update overlap priorities & objectives in cst ############################
    for voi in cst.vois:

      if voi.name in objectivesDict:
        voi.objectives = []

        # Set overlap priority for VOI
        voi.overlap_priority = overlapPriorityDict[voi.name]

        for i in range(len(objectivesDict[voi.name])):
          objectiveName = objectivesDict[voi.name][i]['objectiveName']
          objectiveParameters = objectivesDict[voi.name][i]['parameters']

          # Get instance of objective function from pyRadPlan
          objectiveInstance = get_objective(objectiveName)

          # Set penalty (called "priority" in pyRadPlan) for objective function
          objectiveInstance.priority = objectivesDict[voi.name][i]['penalty']

          # Set parameters for objective function
          for parameter in objectiveInstance.parameter_names:
            if parameter in objectiveParameters:
              # TODO: type check
              setattr(objectiveInstance, parameter, objectiveParameters[parameter])
            else:
              logger.warning(f"Parameter {parameter} not found in objectives table. "
                              f"Using default value: {getattr(objectiveInstance, parameter)}")
          voi.objectives.append(objectiveInstance)


    ########################################## Optimize dose #############################################
    if self.scriptedPlanOptimizer.isCancelRequested():
      return "Optimization stopped before the fluence optimization started (no result)"

    self.progressInfo("optimize fluence")
    logger.info("Starting fluence optimization")

    self._logIterations = self._checkSolver(pln)

    # When stopping is requested, the solver returns its current fluence at the next iteration
    optInfo = {}
    with observe_reports(self._onPyRadPlanReport), observe_control(createComputeControl(self.scriptedPlanOptimizer)):
      fluence = fluence_optimization(ct, cst, stf, dij, pln, opt_info=optInfo)

    resultInfo = optInfo.get('result_info', {})
    logger.info(f"Fluence optimization finished: {resultInfo}")
    if self.scriptedPlanOptimizer.isCancelRequested():
      if resultInfo.get('num_iter') == 0:
        return "Optimization stopped before the first solver iteration (no result)"
      logger.info("Fluence optimization stopped by the user. The best result so far is used.")

    # Result
    result = dij.compute_result_ct_grid(fluence)


    ##################################### Visualize dose in Slicer #######################################
    self.progressInfo("visualize dose")

    # Get global variables for dose volume node naming and hierarchy placement
    shNode = slicer.mrmlScene.GetSubjectHierarchyNode()
    planItemID = shNode.GetItemByDataNode(planNode)
    rxDose = planNode.GetRxDose()

    # Get dose for each and beam
    if (planNode.GetNumberOfBeams() > 1):
      for i, beamName in enumerate(beamNames):
        # Create a new volume node for each beam
        beamDoseVolumeNodeName = f'{planNode.GetName()}_pyRadPlanOptimized_physicalDose_{beamName}'
        beamDoseVolumeNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLScalarVolumeNode", beamDoseVolumeNodeName)
        displayNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLScalarVolumeDisplayNode")
        beamDoseVolumeNode.SetAndObserveDisplayNodeID(displayNode.GetID())
        sitkUtils.PushVolumeToSlicer(result['physical_dose_beam'][i], beamDoseVolumeNode)

        # Place under the plan in the hierarchy
        itemID = shNode.GetItemByDataNode(beamDoseVolumeNode)
        shNode.SetItemParent(itemID, planItemID)

        # Tag & trigger re-evaluation as dose volume
        shNode.SetItemAttribute(itemID, 'DoseUnitName', "Gy")
        shNode.SetItemAttribute(itemID, 'DoseUnitValue', "1.0")
        beamDoseVolumeNode.SetAttribute("DicomRtImport.DoseVolume", "1")
        shNode.RequestOwnerPluginSearch(itemID)
        shNode.ItemModified(itemID)

        # Set colormap
        displayNode.SetAndObserveColorNodeID("vtkMRMLColorTableNodeDose_ColorTable_Relative")
        displayNode.AutoWindowLevelOn()
        displayNode.SetLowerThreshold(0.05*rxDose)
        displayNode.ApplyThresholdOn()

    # Push total dose to volumeNode in Slicer, set name & overlay on CT
    sitkUtils.PushVolumeToSlicer(result["physical_dose"], targetNode = resultOptimizationVolumeNode)
    try:
      resultOptimizationVolumeNodeName = planNode.GetOutputTotalDoseVolumeNode().GetName()
    except AttributeError:
      resultOptimizationVolumeNodeName = str(planNode.GetName())+"_pyRadPlanOptimized_physicalDose"
    resultOptimizationVolumeNode.SetName(resultOptimizationVolumeNodeName)

    return str()
