import slicer
import numpy as np
import logging
from scipy.sparse import csc_matrix
from PlanOptimizers import *
from slicer.i18n import tr as _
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
    # Problem and solver lists filled from pyRadPlan (see updatePlanParameters)
    self._optionsUpdated = False
    self._defineParameters()

  #------------------------------------------------------------------------------
  def _defineParameters(self):
    """
    Settings shown in the module, with the defaults of pyRadPlan 0.9.
    Importing pyRadPlan at startup is slow, so the problem and solver lists are filled from
    pyRadPlan only when the settings are first shown (see updatePlanParameters).
    """

    optimizer = self.scriptedPlanOptimizer
    optimizer.addPlanParameterComboBox("problem", _("Planning problem:"),
      _("Planning problem optimized by pyRadPlan. nonlin_fluence optimizes the beamlet weights for the objectives."),
      ["nonlin_fluence"], "nonlin_fluence")
    optimizer.addPlanParameterComboBox("solver", _("Solver:"),
      _("Solver used by pyRadPlan. ipax and scipy are installed with pyRadPlan, ipopt needs the separately installed ipyopt package."),
      ["ipopt", "ipax", "scipy"], "ipopt")
    optimizer.addPlanParameterSpinBox("max_iter", _("Max iterations:"),
      _("Maximum number of solver iterations."),
      1, 1000000, 500, 10, 0)
    optimizer.addPlanParameterSpinBox("max_time", _("Max time (s):"),
      _("Maximum time of the optimization in seconds (CPU time for ipopt)."),
      1, 86400, 3600, 60, 0)

    # Solver specific settings
    optimizer.addPlanParameterComboBox("scipy_method", _("SciPy method:"),
      _("Minimization method of the scipy solver."),
      ["L-BFGS-B", "TNC", "SLSQP", "trust-constr", "Powell", "Nelder-Mead", "COBYLA", "COBYQA"], "L-BFGS-B")
    optimizer.addPlanParameterNumber("scipy_tol", _("SciPy tolerance:"),
      _("Objective tolerance of the scipy solver (abs_obj_tol, passed to scipy.optimize.minimize as tol)."),
      1e-5)
    optimizer.addPlanParameterNumber("ipopt_tol", _("IPOPT tolerance:"),
      _("Convergence tolerance of the ipopt solver (tol). It stops when the error in the optimality conditions is below this value."),
      1e-10)
    optimizer.addPlanParameterNumber("ipopt_acceptable_tol", _("IPOPT acceptable tolerance:"),
      _("Acceptable convergence tolerance of the ipopt solver (abs_obj_tol, passed to ipopt as acceptable_tol)."),
      1e-6)
    optimizer.addPlanParameterSpinBox("ipopt_acceptable_iter", _("IPOPT acceptable iterations:"),
      _("Number of consecutive iterations that must meet the acceptable tolerance before the ipopt solver stops (acceptable_iter)."),
      1, 1000, 5, 1, 0)
    optimizer.addPlanParameterComboBox("ipopt_mu_strategy", _("IPOPT mu strategy:"),
      _("How the ipopt solver lowers its barrier parameter during the optimization (mu_strategy). \"adaptive\" adjusts it in every iteration, \"monotone\" lowers it step by step."),
      ["adaptive", "monotone"], "adaptive")
    # Only "limited-memory": pyRadPlan 0.9 gives ipopt no exact Hessian, so "exact" would silently fall
    # back to "limited-memory". It may be added again once pyRadPlan provides one.
    optimizer.addPlanParameterComboBox("ipopt_hessian_approximation", _("IPOPT Hessian approximation:"),
      _("Approximation of the second derivatives used by the ipopt solver (hessian_approximation). pyRadPlan provides no exact second derivatives, so only \"limited-memory\" is available."),
      ["limited-memory"], "limited-memory")
    optimizer.addPlanParameterSpinBox("ipopt_limited_memory_max_history", _("IPOPT L-BFGS history size:"),
      _("Number of past iterations the ipopt solver uses to approximate the second derivatives (limited_memory_max_history)."),
      1, 100, 20, 1, 0)

    # Show the solver specific settings only for the selected solver
    for name in ("scipy_tol", "scipy_method"):
      optimizer.setPlanParameterVisibility(name, "solver", ["scipy"])
    for name in ("ipopt_tol", "ipopt_acceptable_tol", "ipopt_acceptable_iter", "ipopt_mu_strategy",
                 "ipopt_hessian_approximation", "ipopt_limited_memory_max_history"):
      optimizer.setPlanParameterVisibility(name, "solver", ["ipopt"])

  #------------------------------------------------------------------------------
  def updatePlanParameters(self, planNode):
    """
    Fill the problem and solver lists from the installed pyRadPlan, once per session.
    Called by the module each time it updates the settings. Returns True if the settings changed.
    """

    if self._optionsUpdated:
      return False
    try:
      from pyRadPlan.optimization.problems import get_available_problems
      from pyRadPlan.optimization.solvers import get_available_solvers
    except ImportError:
      return False  # pyRadPlan is not installed, the module disables the optimizer

    optimizer = self.scriptedPlanOptimizer
    optimizer.setPlanParameterComboBoxOptions("problem", list(get_available_problems()))
    optimizer.setPlanParameterComboBoxOptions("solver", list(get_available_solvers()))

    # Set only once the options are filled, so that a failure is retried on the next call
    self._optionsUpdated = True
    return True

  #------------------------------------------------------------------------------
  def _configureOptimization(self, planNode, pln):
    """
    Set the planning problem, the solver and its settings from the plan's optimizer settings.
    """

    optimizer = self.scriptedPlanOptimizer
    pln.prop_opt["problem"] = optimizer.planParameter(planNode, "problem")
    solver = optimizer.planParameter(planNode, "solver")
    solverConfig = {
      "name": solver,
      "max_iter": optimizer.integerPlanParameter(planNode, "max_iter"),
      "max_time": optimizer.doublePlanParameter(planNode, "max_time"),
    }
    # ipax does not use abs_obj_tol
    if solver == "scipy":
      solverConfig["abs_obj_tol"] = optimizer.doublePlanParameter(planNode, "scipy_tol")
      solverConfig["method"] = optimizer.planParameter(planNode, "scipy_method")
    elif solver == "ipopt":
      solverConfig["abs_obj_tol"] = optimizer.doublePlanParameter(planNode, "ipopt_acceptable_tol")
      solverConfig["options"] = {
        "tol": optimizer.doublePlanParameter(planNode, "ipopt_tol"),
        "acceptable_iter": optimizer.integerPlanParameter(planNode, "ipopt_acceptable_iter"),
        "mu_strategy": optimizer.planParameter(planNode, "ipopt_mu_strategy"),
        "hessian_approximation": optimizer.planParameter(planNode, "ipopt_hessian_approximation"),
        "limited_memory_max_history": optimizer.integerPlanParameter(planNode, "ipopt_limited_memory_max_history"),
      }
    pln.prop_opt["solver"] = solverConfig
    logger.info(f"Planning problem: {pln.prop_opt['problem']}, solver settings: {solverConfig}")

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
    Log which solver pyRadPlan uses. Raises an error if it is not available.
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
      # pyRadPlan only falls back to another solver if none is set in the plan
      raise ValueError(f"Solver '{solverName}' is not available (available: {availableSolvers}). "
                       "Select another solver in the optimizer settings.")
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

    self._configureOptimization(planNode, pln)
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
