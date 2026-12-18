/*==============================================================================

  Copyright (c) Radiation Medicine Program, University Health Network,
  Princess Margaret Hospital, Toronto, ON, Canada. All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  This file was originally developed by Kevin Wang, Princess Margaret Cancer Centre 
  and was supported by Cancer Care Ontario (CCO)'s ACRU program 
  with funds provided by the Ontario Ministry of Health and Long-Term Care
  and Ontario Consortium for Adaptive Interventions in Radiation Oncology (OCAIRO).

==============================================================================*/

#ifndef __qSlicerExternalBeamPlanningModuleWidget_h
#define __qSlicerExternalBeamPlanningModuleWidget_h

// ExternalBeamPlanning includes
#include "qSlicerExternalBeamPlanningModuleExport.h"

// SlicerQt includes
#include "qSlicerAbstractModuleWidget.h"

class qSlicerExternalBeamPlanningModuleWidgetPrivate;
class vtkMRMLNode;
class vtkMRMLRTBeamNode;
class vtkMRMLRTPlanNode;
class QString;
class QItemSelection;

/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
class Q_SLICER_QTMODULES_EXTERNALBEAMPLANNING_EXPORT qSlicerExternalBeamPlanningModuleWidget :
  public qSlicerAbstractModuleWidget
{
  Q_OBJECT

public:
  typedef qSlicerAbstractModuleWidget Superclass;
  qSlicerExternalBeamPlanningModuleWidget(QWidget *parent=nullptr);
  ~qSlicerExternalBeamPlanningModuleWidget() override;

  /// Support of node editing. Selects node in user interface that the user wants to edit
  bool setEditedNode(vtkMRMLNode* node, QString role=QString(), QString context=QString()) override;

public slots:
  /// Set the current MRML scene to the widget
  void setMRMLScene(vtkMRMLScene*) override;

  /// Process loaded scene
  void onSceneImportedEvent();

  /// Update the entire widget based on the current parameter node
  void updateWidgetFromMRML();

public:
  /// Get selected beam node. If there are multiple selections then return the first one
  vtkMRMLRTBeamNode* currentBeamNode();

protected slots:
  /// Plan node serves as parameter set node for this module
  void setPlanNode(vtkMRMLNode*);

  // Plan parameters section
  void referenceVolumeNodeChanged(vtkMRMLNode*);
  void segmentationNodeChanged(vtkMRMLNode*);
  void poisMarkupsNodeChanged(vtkMRMLNode*);

  void targetSegmentsChanged(QStringList targetSegmentIDs);
  void bodySegmentChanged(const QString& segment);
  void isocenterAtTargetCenterCheckboxStateChanged(int state);
  void isocenterCoordinatesChanged(double* isocenterCoordinates);
  void centerViewToIsocenterClicked();

  void radiationModeChanged(int index);
  void inversePlanningCheckboxStateChanged(int state);

  /// Update isocenter controls from isocenter markups fiducial
  void updateIsocenterPosition();

  /// Enable dose calculation and optimization only if the plan has beams
  void updateCalculationButtonsState();

  /// Enable the plan widgets that depend on the capabilities of the plan's dose engine
  void updateDoseEngineDependentWidgets();

  /// Warn if the structure set does not seem to belong to the reference volume
  void updateSegmentationWarning();

  void rxDoseChanged(double);
  void numberOfFractionsChanged(int);
  void doseEngineChanged(const QString &);

  // Output section
  void doseVolumeNodeChanged(vtkMRMLNode*);
  void doseROINodeChanged(vtkMRMLNode*);
  void doseGridSpacingComponentChanged(int index, double value);
  void doseGridSpacingXComponentChanged(double value);
  void doseGridSpacingYComponentChanged(double value);
  void doseGridSpacingZComponentChanged(double value);
  void useCTGridForDoseGridSpacingClicked();
  
  // Calculation buttons
  void calculateDoseClicked();
  void calculateWEDClicked();
  void clearDoseClicked();

  // Dose Optimization buttons
  void PlanOptimizerChanged(const QString&);
  void optimizePlanClicked();

  // Leaf sequencing
  void leafSequencerChanged(const QString&);
  void sequencePlanClicked();

  // Beams section
  void addBeamClicked();
  void removeBeamClicked();

  // ObjectiveTable
  void addObjectiveClicked();
  void removeObjectiveClicked();
  void saveAvailableObjectives();

  // Update functions
  void onLogicModified();
  void onProgressUpdated(double progress);
  void onOptimizerProgressInfoUpdated(QString info);
  void onOptimizerLogMessageAdded(QString message);
  void onDoseEngineLogMessageAdded(QString message);
  void onLeafSequencerProgressInfoUpdated(QString info);

protected:
  /// Disable the module GUI while a calculation is running, except the given widgets of the running section
  void lockWidgetsWhileRunning(QWidget* runningSection, const QList<QWidget*>& keptWidgets);
  /// Enable the widgets again that were disabled by \sa lockWidgetsWhileRunning
  void unlockWidgetsAfterRunning();

protected slots:
  /// Store a changed dose engine, optimizer or leaf sequencer setting in the plan
  void planParameterChanged();

protected:
  void setup() override;
  void enter() override;
  void onEnter();

  /// Show the parameters of the plan's dose engine in the dose engine settings
  void updateDoseEngineSettings();
  /// Show the parameters of the plan's optimizer in the optimizer settings
  void updateOptimizerSettings();
  /// Show the parameters of the plan's leaf sequencer in the sequencer settings
  void updateLeafSequencerSettings();
  /// Populate radiation mode combobox from the modes of the registered dose engines
  void updateRadiationModes();

  // Populate dose engines combobox from registered dose engines
  void updateDoseEngines();

  // Populate optimization engine combobox
  void updatePlanOptimizers();

  /// Populate leaf sequencer combobox from the registered sequencers
  void updateLeafSequencers();

protected:
  QScopedPointer<qSlicerExternalBeamPlanningModuleWidgetPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerExternalBeamPlanningModuleWidget);
  Q_DISABLE_COPY(qSlicerExternalBeamPlanningModuleWidget);
};

#endif
