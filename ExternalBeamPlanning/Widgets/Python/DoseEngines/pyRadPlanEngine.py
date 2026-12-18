import slicer
import sitkUtils
import numpy as np
import logging
import shutil
import time
from scipy.sparse import coo_matrix
from DoseEngines import *
from Python.PyRadPlanUtils import (
  prepareCt,
  prepareCst,
  preparePln,
  PyRadPlanProgressLogger,
  BodySegmentCreationCanceled,
  createComputeControl,
  loadingPyRadPlan,
)

from slicer.i18n import tr as _

# Module logger, so messages can be forwarded to the dose calculation log
logger = logging.getLogger(__name__)

# Loggers whose output is shown in the dose calculation log
_FORWARDED_LOGGERS = ["pyRadPlan", "Python.PyRadPlanUtils"]

class pyRadPlanEngine(AbstractScriptedDoseEngine):
  """ pyRadPlan dose engine for SlicerRT External Beam Planning Module.
  """

  #------------------------------------------------------------------------------
  def __init__(self, scriptedEngine):
    scriptedEngine.name = 'pyRadPlan'
    scriptedEngine.isInverse = True #pyRadPlan has Inverse planning capabilities, i.e., it can compute a dose influence matrix
    scriptedEngine.canDoIonPlan = True
    scriptedEngine.supportsBodySegment = True
    scriptedEngine.canCancel = True
    scriptedEngine.usesNumberOfFractions = True
    scriptedEngine.supportedRadiationModes = ["photons", "protons", "helium", "carbon", "oxygen", "VHEE"]
    scriptedEngine.totalDoseVolumeNameSuffix = "_pyRadPlanForward_physicalDose"
    scriptedEngine.useRelativeDoseColorTable = True
    AbstractScriptedDoseEngine.__init__(self, scriptedEngine)
    # Radiation mode the settings are defined for
    self._radiationMode = None

  #------------------------------------------------------------------------------
  def updatePlanParameters(self, planNode):
    """
    Define the settings for the radiation mode of the plan, with the machines, dose calculation
    algorithms and energies of the installed pyRadPlan. Called by the module each time it updates
    the settings, and before each calculation (see preparePln). Returns True if the settings changed.
    """

    radiationMode = planNode.GetRadiationMode()
    if radiationMode == self._radiationMode:
      return False
    try:
      with loadingPyRadPlan("pyRadPlan.dose.engines"):
        from pyRadPlan.machines import get_available_machines, load_from_name
        from pyRadPlan.dose.engines import get_available_engines
        from pyRadPlan.plan import Plan
    except ImportError:
      return False  # pyRadPlan is not installed, the module disables the dose engine

    engine = self.scriptedEngine
    engine.clearPlanParameterDefinitions()

    machines = get_available_machines(radiationMode)[radiationMode]
    # Default machine of pyRadPlan plans, or the first machine if the radiation mode doesn't have it
    defaultMachine = Plan.model_fields["machine"].default
    engine.addPlanParameterComboBox("machine", _("Machine:"),
      _("Treatment machine with the base data of the radiation mode."),
      machines, defaultMachine if defaultMachine in machines else next(iter(machines), ""))
    # TOPAS only writes the simulation files, the dose would have to be simulated and read in separately.
    # FRED is only available if its executable is installed.
    algorithms = [name for name in get_available_engines(radiationMode)
      if name != "TOPAS" and (name != "FRED" or shutil.which("fred"))]
    engine.addPlanParameterComboBox("engine", _("Algorithm:"),
      _("Dose calculation algorithm of pyRadPlan. SVDPB and HongPB are pencil beam algorithms. The Monte Carlo code FRED is available if it is installed (fred in the PATH)."),
      algorithms, next(iter(algorithms), ""))

    isIon = radiationMode not in ("photons", "VHEE")
    engine.addPlanParameterSpinBox("bixel_width", _("Bixel width (mm):"),
      _("Distance between neighboring spots perpendicular to the beam.") if isIon
      else _("Width of the beamlets in the beam's eye view."),
      1, 50, 5, 0.5, 1)

    # Photons and VHEE use one energy per beam, ions an energy per spot from the target depth
    if not isIon:
      energies = sorted({float(energy) for machine in machines
        for energy in np.atleast_1d(load_from_name(radiationMode, machine).energies)})
      unit = "MV" if radiationMode == "photons" else "MeV"
      engine.addPlanParameterComboBox("energy", _("Energy ({unit}):").format(unit=unit),
        _("Beam energy. The options are the energies of all machines of the radiation mode."),
        [f"{energy:g}" for energy in energies], "6" if radiationMode == "photons" else "200")
    else:
      engine.addPlanParameterSpinBox("longitudinal_spot_spacing", _("Longitudinal spot spacing (mm):"),
        _("Distance between the Bragg peaks of neighboring energy layers along the beam."),
        0.5, 50, 2, 0.5, 1)

    # Set only once all settings are defined, so that a failure is retried on the next call
    self._radiationMode = radiationMode
    return True

  #------------------------------------------------------------------------------
  def _runWithLog(self, calculation, beamNode, description):
    from pyRadPlan.core import observe_reports, observe_control, ComputeCancelledError

    with self.forwardLogging(_FORWARDED_LOGGERS) as logHandler:
      try:
        logger.info(f"Starting pyRadPlan {description} for beam '{beamNode.GetName()}'")
        with observe_reports(PyRadPlanProgressLogger(self.log, flush=logHandler.flush)), \
             observe_control(createComputeControl(self.scriptedEngine)):
          return calculation(beamNode)
      except BodySegmentCreationCanceled as e:
        logger.warning(f"pyRadPlan {description} stopped: {e}")
        return f"pyRadPlan {description} stopped: {e}"
      except ComputeCancelledError:
        logger.info(f"pyRadPlan {description} cancelled for beam '{beamNode.GetName()}'")
        return f"pyRadPlan {description} cancelled"
      except Exception as e:
        # Traceback goes to the dose calculation log and the error log
        logger.exception(f"pyRadPlan {description} failed")
        return f"pyRadPlan {description} failed for beam '{beamNode.GetName()}': {e}"

  #------------------------------------------------------------------------------
  def _stopIfCancelRequested(self):
    """Stop between steps that pyRadPlan does not check itself, e.g. after the stf generation."""
    from pyRadPlan.core import ComputeCancelledError
    if self.scriptedEngine.isCancelRequested():
      raise ComputeCancelledError("Cancelled on request")

  #------------------------------------------------------------------------------
  def calculateDoseUsingEngine(self, beamNode, resultDoseVolumeNode):
    return self._runWithLog(lambda beam: self._calculateDose(beam, resultDoseVolumeNode), beamNode, "dose calculation")

  #------------------------------------------------------------------------------
  def calculateDoseInfluenceMatrixUsingEngine(self, beamNode):
    return self._runWithLog(self._calculateDoseInfluenceMatrix, beamNode, "dose influence matrix calculation")

  #------------------------------------------------------------------------------
  def _calculateDose(self, beamNode, resultDoseVolumeNode):

    #################################### Import pyRadPlan libraries ######################################
    from pyRadPlan import (
      generate_stf,
      calc_dose_influence,
      calc_dose_forward
    )

    # Photons: dose of the field shaped by the jaws and MLC of the beam. pyRadPlan has no field shapes for
    # the other radiation modes.
    planNode = beamNode.GetParentPlanNode()
    useBeamFieldShape = (planNode.GetRadiationMode() == "photons")


    ##################################### Prepare data structures ########################################
    # Prepare the ct
    tStart = time.time()
    ct = prepareCt(beamNode)
    tEnd = time.time()
    logger.info(f"Time to prepare CT: {tEnd - tStart}")

    # Prepare the cst (segmentations)
    tStart = time.time()
    cst = prepareCst(beamNode, ct, needBody=True)
    tEnd = time.time()
    logger.info(f"Time to prepare CST: {tEnd - tStart}")

    # Prepare the plan configuration
    tStart = time.time()
    pln = preparePln(beamNode, ct, useBeamFieldShape=useBeamFieldShape)
    tEnd = time.time()
    logger.info(f"Time to prepare PLN: {tEnd - tStart}")

    # Generate Steering Geometry ("stf")
    tStart = time.time()
    stf = generate_stf(ct, cst, pln)
    tEnd = time.time()
    logger.info(f"Time to generate STF: {tEnd - tStart}")
    self._stopIfCancelRequested()

    if useBeamFieldShape:
      # Dose of the field for weight 1. The beam weight is applied when the beam doses are added up to the total dose.
      tStart = time.time()
      result = calc_dose_forward(ct, cst, stf, pln, np.ones(stf.total_number_of_bixels))
      tEnd = time.time()
      logger.info(f"Time to calculate dose: {tEnd - tStart}")
    else:
      # Calculate Dose Influence Matrix ("dij")
      tStart = time.time()
      dij = calc_dose_influence(ct, cst, stf, pln)
      tEnd = time.time()
      logger.info(f"Time to calculate Dij: {tEnd - tStart}")

      # TEMPORARY: use uniform fluence, until the other radiation modes have a forward dose
      fluence = np.ones(dij.total_num_of_bixels)
      result = dij.compute_result_ct_grid(fluence)


    ##################################### Visualize dose in Slicer #######################################
    totalDose = result["physical_dose"].values

    referenceVolumeNode = planNode.GetReferenceVolumeNode()

    # Push total dose to volumeNode in Slicer, set name & overlay on CT
    sitkUtils.PushVolumeToSlicer(totalDose, targetNode = resultDoseVolumeNode)
    resultDoseNodeName = f"{planNode.GetName()}_pyRadPlanForward_physicalDose_{beamNode.GetName()}"
    resultDoseVolumeNode.SetName(resultDoseNodeName)
    slicer.util.setSliceViewerLayers(background=referenceVolumeNode, foreground=resultDoseVolumeNode)
    slicer.util.setSliceViewerLayers(foregroundOpacity=1)

    return str() #return empty string to indicate success
    
  #------------------------------------------------------------------------------
  def _calculateDoseInfluenceMatrix(self, beamNode):

    #################################### Import pyRadPlan libraries ######################################
    from pyRadPlan import (
      generate_stf,
      calc_dose_influence
    )


    ##################################### Prepare data structures ########################################
    # Prepare the ct
    tStart = time.time()
    ct = prepareCt(beamNode)
    tEnd = time.time()
    logger.info(f"Time to prepare CT: {tEnd - tStart}")

    # Prepare the cst (segmentations)
    tStart = time.time()
    cst = prepareCst(beamNode, ct, needBody=True)
    tEnd = time.time()
    logger.info(f"Time to prepare CST: {tEnd - tStart}")

    # Prepare the plan configuration
    tStart = time.time()
    pln = preparePln(beamNode, ct)
    tEnd = time.time()
    logger.info(f"Time to prepare PLN: {tEnd - tStart}")

    # Generate Steering Geometry ("stf")
    tStart = time.time()
    stf = generate_stf(ct, cst, pln)
    tEnd = time.time()
    logger.info(f"Time to generate STF: {tEnd - tStart}")
    self._stopIfCancelRequested()

    # Calculate Dose Influence Matrix ("dij")
    tStart = time.time()
    dij = calc_dose_influence(ct, cst, stf, pln)
    tEnd = time.time()
    logger.info(f"Time to calculate Dij: {tEnd - tStart}")


    ###################################### Store dose in beamNode ########################################

    # Optimize storage such that we don't have multiple instances in memory
    # we use a coo matrix here as it is the most efficient way to get the matrix into slicer
    doseMatrix = coo_matrix(dij.physical_dose.flat[0])

    # pyRadPlan centers the dose grid on the CT, so its origin differs from the CT origin
    doseGridOrigin = dij.dose_grid.origin
    beamNode.SetDoseInfluenceMatrixFromTriplets(
      doseMatrix.shape[0], doseMatrix.shape[1],
      doseMatrix.row,
      doseMatrix.col,
      doseMatrix.data,
      dij.dose_grid.dimensions, #set dimensions of dose grid in beamNode for which the dose influence matrix is defined
      dij.dose_grid.resolution_vector, #set spacing of dose grid in beamNode for which the dose influence matrix is defined
      [-doseGridOrigin[0], -doseGridOrigin[1], doseGridOrigin[2]] #origin from pyRadPlan's LPS to Slicer's RAS (x and y flipped)
    )
    
    return str() #return empty string to indicate success
    
