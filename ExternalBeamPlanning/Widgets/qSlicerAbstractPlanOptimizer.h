/*==============================================================================

  Copyright (c) German Cancer Research Center (DKFZ),
  Heidelberg, Germany. All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  This file was originally developed by Niklas Wahl, German Cancer Research Center (DKFZ).

==============================================================================*/

#ifndef __qSlicerAbstractPlanOptimizer_h
#define __qSlicerAbstractPlanOptimizer_h

// ExternalBeamPlanning includes
#include "qSlicerExternalBeamPlanningModuleWidgetsExport.h"
#include "qSlicerAbstractObjective.h"
#include "qSlicerAbstractPlanParameterEngine.h"

// Qt includes
#include <QList>
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QVariant>

// VTK includes
#include <vtkSmartPointer.h>

class qSlicerAbstractPlanOptimizerPrivate;
class vtkMRMLScalarVolumeNode;
class vtkMRMLRTBeamNode;
class vtkMRMLRTPlanNode;
class vtkMRMLNode;
class vtkMRMLRTObjectiveNode;

/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
/// \brief Abstract plan optimization algorithm that can be used in the
///        External Beam Planning SlicerRT module as a base class for specific plan optimizer plugins
class Q_SLICER_MODULE_EXTERNALBEAMPLANNING_WIDGETS_EXPORT qSlicerAbstractPlanOptimizer : public qSlicerAbstractPlanParameterEngine
{
  Q_OBJECT

  /// This property stores the name of the plan optimizer.
  /// Cannot be empty.
  /// \sa name(), \sa setName()
  Q_PROPERTY(QString name READ name WRITE setName)
  Q_PROPERTY(bool canCancel READ canCancel WRITE setCanCancel)

public:
  /// Maximum Gray value for visualization window/level of the newly created dose volumes
  static double DEFAULT_DOSE_VOLUME_WINDOW_LEVEL_MAXIMUM;
  /// Beam node attribute with the short name of the optimizer of the beam's optimized fluence \sa shortName
  static const char* OPTIMIZED_FLUENCE_OPTIMIZER_ATTRIBUTE_NAME;

public:
  typedef qSlicerAbstractPlanParameterEngine Superclass;
  /// Constructor
  explicit qSlicerAbstractPlanOptimizer(QObject* parent=nullptr);
  /// Destructor
  ~qSlicerAbstractPlanOptimizer() override;

  /// Get plan optimizer name
  QString name()const override;
  /// Short name for node names, e.g. of a sequenced plan. The name without spaces by default.
  virtual QString shortName()const;
  /// Set the name of the plan optimizer
  /// NOTE: name must be defined in constructor in C++ engines, this can only be used in python scripted ones
  virtual void setName(QString name);

  /// Whether the optimizer can stop early and return its best result so far when cancelling is requested
  bool canCancel()const;
  /// Set cancel support
  /// NOTE: this can only be used in python scripted ones, C++ optimizers set it in the constructor
  virtual void setCanCancel(bool canCancel);

  /// Request to stop the running optimization.
  /// Optimizers that support it check \sa isCancelRequested during the optimization
  /// and return their best result so far.
  Q_INVOKABLE void requestCancel();

  /// Whether stopping the running optimization was requested
  Q_INVOKABLE bool isCancelRequested()const;

public:
  /// Structure to represent objective functions (only name and parameters)
  struct ObjectiveStruct
  {
    QString name;
    QMap<QString, QVariant> parameters;
    bool isConstraint = false;
  };

signals:
  /// Short status text shown next to the Optimize button (e.g. current stage)
  void progressInfoUpdated(QString info);
  /// Detailed message for the optimization log (e.g. solver iterations, warnings).
  /// Python optimizers can route their logging output here, see AbstractScriptedPlanOptimizer.forwardLogging
  void logMessageAdded(QString message);

// Optimization calculation related functions
public:
  /// Perform optimization on a plan
  /// \param planNode Plan which is optimized.
  /// \return Error message. Empty string on success
  QString optimizePlan(vtkMRMLRTPlanNode* planNode);

  /// Get available objective functions (only name and parameters) for the plan optimizer
  std::vector<ObjectiveStruct> getAvailableObjectives();
  /// Set available objective functions (only name and parameters) for the plan optimizer 
  virtual void setAvailableObjectives();

  /// Get saved objectives for the plan optimizer
  std::vector<vtkSmartPointer<vtkMRMLRTObjectiveNode>> getSavedObjectiveNodes();

  /// Save objectiveNode in optimizer (in savedObjectiveNodes)
  void saveObjectiveNodeInOptimizer(vtkSmartPointer<vtkMRMLRTObjectiveNode> objectiveNode);

  /// Remove all objectiveNodes from optimizer (clear savedObjectiveNodes)
  void removeAllObjectiveNodes();

// API functions to implement in the subclass
protected:
  /// Optimize for a plan. Called by \sa CalculateOptimization that performs actions generic
  /// to any plan optimizer before and after calculation.
  /// This is the method that needs to be implemented in each engine.
  /// It also stores the optimized bixel weights of each beam with vtkMRMLRTBeamNode::SetOptimizedFluence.
  /// \param planNode Plan which is optimized.
  /// \param objectives List of objective nodes defining the objectives for the plan optimization
  /// \param resultOptimizationVolumeNode Output volume node for the result optimized dose. It is created by \sa optimizePlan
  virtual QString optimizePlanUsingOptimizer(
    vtkMRMLRTPlanNode* planNode,
    std::vector<vtkSmartPointer<vtkMRMLRTObjectiveNode>> objectives,
    vtkMRMLScalarVolumeNode* resultOptimizationVolumeNode ) = 0;

  /// Log which beams got an optimized fluence, and warn if its size does not match the dose influence matrix
  void logOptimizedFluence(const std::vector<vtkMRMLRTBeamNode*>& beams);

protected:
  /// Name of the engine. Must be set in plan optimizer constructor
  QString m_Name;

  /// Can the optimizer stop early when cancelling is requested? False by default
  bool m_CanCancel = false;

  /// Set by \sa requestCancel, reset by the plan optimizer logic at the start of each optimization
  bool m_CancelRequested = false;

protected:
  QScopedPointer<qSlicerAbstractPlanOptimizerPrivate> d_ptr;

  /// Available objective functions (only name and parameters)
  std::vector<ObjectiveStruct> availableObjectives;

  /// Saved objectiveNodes
  std::vector<vtkSmartPointer<vtkMRMLRTObjectiveNode>> savedObjectiveNodes;

private:
  Q_DECLARE_PRIVATE(qSlicerAbstractPlanOptimizer);
  Q_DISABLE_COPY(qSlicerAbstractPlanOptimizer);
  friend class qSlicerPlanOptimizerPluginHandler;
  friend class qSlicerPlanOptimizerLogic;
  friend class qSlicerExternalBeamPlanningModuleWidget;

public:
  /// Add result optimized dose volume to plan
  /// \param resultOptimizedDose Dose volume to add to plan as result
  /// \param planNode Plan node to add dose as result to
  /// \param replace Remove referenced dose volume if already exists. True by default
  Q_INVOKABLE void addResultOptimizedDose(vtkMRMLScalarVolumeNode* resultOptimizedDose, vtkMRMLRTPlanNode* planNode, bool replace = true);
};
Q_DECLARE_METATYPE(qSlicerAbstractPlanOptimizer::ObjectiveStruct)

#endif
