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
class Q_SLICER_MODULE_EXTERNALBEAMPLANNING_WIDGETS_EXPORT qSlicerAbstractPlanOptimizer : public QObject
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

public:
  typedef QObject Superclass;
  /// Constructor
  explicit qSlicerAbstractPlanOptimizer(QObject* parent=nullptr);
  /// Destructor
  ~qSlicerAbstractPlanOptimizer() override;

  /// Get plan optimizer name
  virtual QString name()const;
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

  /// Widget types of optimizer parameters
  enum ParameterType
  {
    SpinBoxParameter,
    NumberParameter,
    ComboBoxParameter,
    CheckBoxParameter,
    LineEditParameter
  };

  /// Optimizer parameter shown in the optimizer settings of the module \sa addParameterSpinBox
  struct ParameterStruct
  {
    QString name;
    QString label;
    QString tooltip;
    ParameterType type = LineEditParameter;
    QVariant defaultValue;
    double minimumValue = 0.0;
    double maximumValue = 0.0;
    double stepSize = 1.0;
    int precision = 0;
    QStringList options;
    /// Controlling parameters and the values for which this parameter is shown.
    /// Without entries, the parameter is always visible. \sa setParameterVisibility
    QMap<QString, QStringList> visibilityConditions;
  };

  /// Get the parameters defined by the optimizer
  QList<ParameterStruct> parameters() const;

  /// Update the parameters before the module shows them, e.g. options that are expensive to
  /// get at startup. Called once per session, when the optimizer settings are first shown.
  virtual void updateParameters();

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
  /// \param planNode Plan which is optimized.
  /// \param objectives List of objective nodes defining the objectives for the plan optimization
  /// \param resultOptimizationVolumeNode Output volume node for the result optimized dose. It is created by \sa optimizePlan
  virtual QString optimizePlanUsingOptimizer(
    vtkMRMLRTPlanNode* planNode,
    std::vector<vtkSmartPointer<vtkMRMLRTObjectiveNode>> objectives,
    vtkMRMLScalarVolumeNode* resultOptimizationVolumeNode ) = 0;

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

// Optimizer parameters. They are defined in the optimizer constructor (or __init__ in Python),
// shown in the optimizer settings of the module and stored in the plan node as attributes,
// so they are saved with the scene. All parameters are stored in the plan when the optimizer is
// selected in the module and before each optimization, and those of other optimizers are removed
// when the optimizer is changed in the module. The values are read in optimizePlanUsingOptimizer.
public:
  /// Add an integer (precision 0) or decimal parameter edited with a spin box
  Q_INVOKABLE void addParameterSpinBox(QString name, QString label, QString tooltip,
    double minimumValue, double maximumValue, double defaultValue, double stepSize, int precision);
  /// Add a decimal parameter edited as text, e.g. tolerances in scientific notation (1e-10)
  Q_INVOKABLE void addParameterNumber(QString name, QString label, QString tooltip, double defaultValue);
  /// Add a parameter with a list of options. The value is the option text.
  Q_INVOKABLE void addParameterComboBox(QString name, QString label, QString tooltip,
    QStringList options, QString defaultOption);
  /// Add a boolean parameter
  Q_INVOKABLE void addParameterCheckBox(QString name, QString label, QString tooltip, bool defaultValue);
  /// Add a text parameter
  Q_INVOKABLE void addParameterLineEdit(QString name, QString label, QString tooltip, QString defaultValue);
  /// Show a parameter only if the selected value of another parameter is one of the condition values.
  Q_INVOKABLE void setParameterVisibility(QString name, QString controllingParameter, QStringList conditionValues);
  /// Set the options of a combo box parameter. If the default option is not among them,
  /// the first option becomes the default.
  Q_INVOKABLE void setParameterComboBoxOptions(QString name, QStringList options);
  /// Check if a parameter is shown for the values of a plan \sa setParameterVisibility
  Q_INVOKABLE bool isParameterVisible(vtkMRMLRTPlanNode* planNode, QString name);

  /// Get parameter value of a plan. Returns the default value if it is not set in the plan.
  Q_INVOKABLE QString parameter(vtkMRMLRTPlanNode* planNode, QString name);
  /// Get integer parameter value of a plan. Invalid values (e.g. typos) give a warning,
  /// and the default value is used. \sa parameter
  Q_INVOKABLE int integerParameter(vtkMRMLRTPlanNode* planNode, QString name);
  /// Get decimal parameter value of a plan. Invalid values give a warning, and the default value is used.
  Q_INVOKABLE double doubleParameter(vtkMRMLRTPlanNode* planNode, QString name);
  /// Get boolean parameter value of a plan ("true"/"false" or 1/0). Invalid values give a warning,
  /// and the default value is used.
  Q_INVOKABLE bool booleanParameter(vtkMRMLRTPlanNode* planNode, QString name);
  /// Set parameter value of a plan
  Q_INVOKABLE void setParameter(vtkMRMLRTPlanNode* planNode, QString name, QVariant value);
  /// Store the default value of each parameter that is not set in the plan. Set values are kept.
  Q_INVOKABLE void setMissingParametersToDefault(vtkMRMLRTPlanNode* planNode);
  /// Remove all parameters of this optimizer from the plan, e.g. when another optimizer is selected
  Q_INVOKABLE void removeParameters(vtkMRMLRTPlanNode* planNode);

  /// Get the plan node attribute name of a parameter (prefixed by the optimizer name)
  QString parameterAttributeName(QString name);

protected:
  /// Add a parameter, replacing one with the same name
  void addParameter(const ParameterStruct& parameter);
  /// Get a defined parameter by name, nullptr (with a warning) if not found
  ParameterStruct* findParameter(QString name);
  /// Check if the visibility of a parameter depends on another one, directly or through others
  bool visibilityDependsOn(QString name, QString controllingParameter);
  /// Get the default value of a parameter whose stored value is invalid, with a warning
  QVariant parameterDefaultValue(QString name, QString invalidValue);

  /// Parameters defined by the optimizer
  QList<ParameterStruct> m_Parameters;

public:
  /// Add result optimized dose volume to plan
  /// \param resultOptimizedDose Dose volume to add to plan as result
  /// \param planNode Plan node to add dose as result to
  /// \param replace Remove referenced dose volume if already exists. True by default
  Q_INVOKABLE void addResultOptimizedDose(vtkMRMLScalarVolumeNode* resultOptimizedDose, vtkMRMLRTPlanNode* planNode, bool replace = true);
};
Q_DECLARE_METATYPE(qSlicerAbstractPlanOptimizer::ObjectiveStruct)

#endif
