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

  This file was originally developed by Lina Bucher, German Cancer Research Center (DKFZ).

==============================================================================*/

#ifndef __qSlicerAbstractPlanParameterEngine_h
#define __qSlicerAbstractPlanParameterEngine_h

// ExternalBeamPlanning includes
#include "qSlicerExternalBeamPlanningModuleWidgetsExport.h"

// Qt includes
#include <QList>
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QVariant>

class vtkMRMLRTPlanNode;

/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
/// \brief Base class of dose engines, plan optimizers and leaf sequencers for their settings stored in the plan
///
/// The plan parameters are defined in the constructor (or __init__ in Python), shown in the settings
/// section of the engine in the module and stored in the plan node as attributes, so they are saved
/// with the scene. All parameters are stored in the plan when the engine is selected in the module
/// and before each calculation, and those of other engines of the same kind are removed when the
/// engine is changed in the module.
class Q_SLICER_MODULE_EXTERNALBEAMPLANNING_WIDGETS_EXPORT qSlicerAbstractPlanParameterEngine : public QObject
{
  Q_OBJECT

public:
  typedef QObject Superclass;
  /// Constructor
  /// \param engineType Type of engine, used as prefix of the plan attributes (e.g. "DoseEngine")
  explicit qSlicerAbstractPlanParameterEngine(QString engineType, QObject* parent=nullptr);
  /// Destructor
  ~qSlicerAbstractPlanParameterEngine() override;

  /// Get engine name
  virtual QString name()const = 0;

public:
  /// Widget types of plan parameters
  enum PlanParameterType
  {
    SpinBoxParameter,
    NumberParameter,
    ComboBoxParameter,
    CheckBoxParameter,
    LineEditParameter
  };

  /// Plan parameter shown in the settings of the engine in the module \sa addPlanParameterSpinBox
  struct PlanParameterStruct
  {
    QString name;
    QString label;
    QString tooltip;
    PlanParameterType type = LineEditParameter;
    QVariant defaultValue;
    double minimumValue = 0.0;
    double maximumValue = 0.0;
    double stepSize = 1.0;
    int precision = 0;
    QStringList options;
    /// Controlling parameters and the values for which this parameter is shown.
    /// Without entries, the parameter is always visible. \sa setPlanParameterVisibility
    QMap<QString, QStringList> visibilityConditions;
  };

  /// Get the plan parameters defined by the engine
  QList<PlanParameterStruct> planParameters() const;

  /// Update the plan parameters for a plan before the module shows them, e.g. options that are
  /// expensive to get at startup or that depend on the radiation mode. Called each time the module
  /// updates the settings of the engine, so it should return quickly if nothing changed.
  /// \return True if the parameters changed
  virtual bool updatePlanParameters(vtkMRMLRTPlanNode* planNode);

public:
  /// Add an integer (precision 0) or decimal parameter edited with a spin box
  Q_INVOKABLE void addPlanParameterSpinBox(QString name, QString label, QString tooltip,
    double minimumValue, double maximumValue, double defaultValue, double stepSize, int precision);
  /// Add a decimal parameter edited as text, e.g. tolerances in scientific notation (1e-10)
  Q_INVOKABLE void addPlanParameterNumber(QString name, QString label, QString tooltip, double defaultValue);
  /// Add a parameter with a list of options. The value is the option text.
  Q_INVOKABLE void addPlanParameterComboBox(QString name, QString label, QString tooltip,
    QStringList options, QString defaultOption);
  /// Add a boolean parameter
  Q_INVOKABLE void addPlanParameterCheckBox(QString name, QString label, QString tooltip, bool defaultValue);
  /// Add a text parameter
  Q_INVOKABLE void addPlanParameterLineEdit(QString name, QString label, QString tooltip, QString defaultValue);
  /// Show a parameter only if the selected value of another parameter is one of the condition values.
  Q_INVOKABLE void setPlanParameterVisibility(QString name, QString controllingParameter, QStringList conditionValues);
  /// Set the options of a combo box parameter. If the default option is not among them,
  /// the first option becomes the default.
  Q_INVOKABLE void setPlanParameterComboBoxOptions(QString name, QStringList options);
  /// Check if a parameter is shown for the values of a plan \sa setPlanParameterVisibility
  Q_INVOKABLE bool isPlanParameterVisible(vtkMRMLRTPlanNode* planNode, QString name);
  /// Remove all parameter definitions, e.g. to define them again for another radiation mode.
  /// The values stored in plans are kept.
  Q_INVOKABLE void clearPlanParameterDefinitions();

  /// Get parameter value of a plan. Returns the default value if it is not set in the plan,
  /// or if it is not among the options of a combo box parameter.
  Q_INVOKABLE QString planParameter(vtkMRMLRTPlanNode* planNode, QString name);
  /// Get integer parameter value of a plan. Invalid values (e.g. typos) give a warning,
  /// and the default value is used. \sa planParameter
  Q_INVOKABLE int integerPlanParameter(vtkMRMLRTPlanNode* planNode, QString name);
  /// Get decimal parameter value of a plan. Invalid values give a warning, and the default value is used.
  Q_INVOKABLE double doublePlanParameter(vtkMRMLRTPlanNode* planNode, QString name);
  /// Get boolean parameter value of a plan ("true"/"false" or 1/0). Invalid values give a warning,
  /// and the default value is used.
  Q_INVOKABLE bool booleanPlanParameter(vtkMRMLRTPlanNode* planNode, QString name);
  /// Set parameter value of a plan
  Q_INVOKABLE void setPlanParameter(vtkMRMLRTPlanNode* planNode, QString name, QVariant value);
  /// Store the default value of each parameter that is not set in the plan, or whose value is not
  /// among the options of a combo box parameter. Other set values are kept.
  Q_INVOKABLE void setMissingPlanParametersToDefault(vtkMRMLRTPlanNode* planNode);
  /// Remove all parameters of this engine from the plan, e.g. when another engine is selected
  Q_INVOKABLE void removePlanParameters(vtkMRMLRTPlanNode* planNode);

  /// Get the plan node attribute name of a parameter, prefixed by the engine type and name
  /// (e.g. "DoseEngine.pyRadPlan.machine")
  QString planParameterAttributeName(QString name);

protected:
  /// Add a parameter, replacing one with the same name
  void addPlanParameter(const PlanParameterStruct& parameter);
  /// Get a defined parameter by name, nullptr (with a warning) if not found
  PlanParameterStruct* findPlanParameter(QString name);
  /// Check if the visibility of a parameter depends on another one, directly or through others
  bool visibilityDependsOn(QString name, QString controllingParameter);
  /// Get the default value of a parameter whose stored value is invalid, with a warning
  QVariant planParameterDefaultValue(QString name, QString invalidValue);

  /// Type of engine, prefix of the plan attributes
  QString m_EngineType;
  /// Plan parameters defined by the engine
  QList<PlanParameterStruct> m_PlanParameters;

private:
  Q_DISABLE_COPY(qSlicerAbstractPlanParameterEngine);
};

#endif
