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

// ExternalBeamPlanning includes
#include "qSlicerAbstractPlanParameterEngine.h"

// Beams includes
#include "vtkMRMLRTPlanNode.h"

// Qt includes
#include <QDebug>

//----------------------------------------------------------------------------
qSlicerAbstractPlanParameterEngine::qSlicerAbstractPlanParameterEngine(QString engineType, QObject* parent)
  : Superclass(parent)
  , m_EngineType(engineType)
{
}

//----------------------------------------------------------------------------
qSlicerAbstractPlanParameterEngine::~qSlicerAbstractPlanParameterEngine() = default;

//-----------------------------------------------------------------------------
QList<qSlicerAbstractPlanParameterEngine::PlanParameterStruct> qSlicerAbstractPlanParameterEngine::planParameters() const
{
  return this->m_PlanParameters;
}

//-----------------------------------------------------------------------------
bool qSlicerAbstractPlanParameterEngine::updatePlanParameters(vtkMRMLRTPlanNode* vtkNotUsed(planNode))
{
  return false;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::clearPlanParameterDefinitions()
{
  this->m_PlanParameters.clear();
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::addPlanParameter(const PlanParameterStruct& parameter)
{
  for (int i = 0; i < this->m_PlanParameters.size(); ++i)
  {
    if (this->m_PlanParameters[i].name == parameter.name)
    {
      this->m_PlanParameters[i] = parameter;
      return;
    }
  }
  this->m_PlanParameters << parameter;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::addPlanParameterSpinBox(QString name, QString label, QString tooltip,
  double minimumValue, double maximumValue, double defaultValue, double stepSize, int precision)
{
  PlanParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = SpinBoxParameter;
  parameter.minimumValue = minimumValue;
  parameter.maximumValue = maximumValue;
  parameter.stepSize = stepSize;
  parameter.precision = precision;
  parameter.defaultValue = (precision == 0 ? QVariant(qRound(defaultValue)) : QVariant(defaultValue));
  this->addPlanParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::addPlanParameterNumber(QString name, QString label, QString tooltip, double defaultValue)
{
  PlanParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = NumberParameter;
  parameter.defaultValue = defaultValue;
  this->addPlanParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::addPlanParameterComboBox(QString name, QString label, QString tooltip,
  QStringList options, QString defaultOption)
{
  PlanParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = ComboBoxParameter;
  parameter.options = options;
  parameter.defaultValue = defaultOption;
  this->addPlanParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::addPlanParameterCheckBox(QString name, QString label, QString tooltip, bool defaultValue)
{
  PlanParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = CheckBoxParameter;
  parameter.defaultValue = defaultValue;
  this->addPlanParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::addPlanParameterLineEdit(QString name, QString label, QString tooltip, QString defaultValue)
{
  PlanParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = LineEditParameter;
  parameter.defaultValue = defaultValue;
  this->addPlanParameter(parameter);
}

//-----------------------------------------------------------------------------
qSlicerAbstractPlanParameterEngine::PlanParameterStruct* qSlicerAbstractPlanParameterEngine::findPlanParameter(QString name)
{
  for (PlanParameterStruct& parameter : this->m_PlanParameters)
  {
    if (parameter.name == name)
    {
      return &parameter;
    }
  }
  qWarning() << Q_FUNC_INFO << ": Unknown parameter" << name << "of" << this->m_EngineType << this->name();
  return nullptr;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::setPlanParameterVisibility(QString name, QString controllingParameter, QStringList conditionValues)
{
  PlanParameterStruct* parameter = this->findPlanParameter(name);
  if (!parameter || !this->findPlanParameter(controllingParameter))
  {
    return;
  }
  // Parameters depending on each other would hide each other endlessly
  if (controllingParameter == name || this->visibilityDependsOn(controllingParameter, name))
  {
    qWarning() << Q_FUNC_INFO << ": Visibility of parameter" << name << "cannot depend on" << controllingParameter
      << "of" << this->m_EngineType << this->name() << ", as it would depend on itself";
    return;
  }
  parameter->visibilityConditions[controllingParameter] = conditionValues;
}

//-----------------------------------------------------------------------------
bool qSlicerAbstractPlanParameterEngine::visibilityDependsOn(QString name, QString controllingParameter)
{
  PlanParameterStruct* parameter = this->findPlanParameter(name);
  if (!parameter)
  {
    return false;
  }
  for (const QString& conditionParameter : parameter->visibilityConditions.keys())
  {
    // Directly, or through a chain of conditions of the condition parameter
    if (conditionParameter == controllingParameter || this->visibilityDependsOn(conditionParameter, controllingParameter))
    {
      return true;
    }
  }
  return false;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::setPlanParameterComboBoxOptions(QString name, QStringList options)
{
  PlanParameterStruct* parameter = this->findPlanParameter(name);
  if (!parameter)
  {
    return;
  }
  if (parameter->type != ComboBoxParameter)
  {
    qWarning() << Q_FUNC_INFO << ": Parameter" << name << "of" << this->m_EngineType << this->name() << "is not a combo box";
    return;
  }
  parameter->options = options;
  // A default that is not among the options is replaced by the first option
  if (!options.isEmpty() && !options.contains(parameter->defaultValue.toString()))
  {
    parameter->defaultValue = options.first();
  }
}

//-----------------------------------------------------------------------------
bool qSlicerAbstractPlanParameterEngine::isPlanParameterVisible(vtkMRMLRTPlanNode* planNode, QString name)
{
  PlanParameterStruct* parameter = this->findPlanParameter(name);
  if (!parameter)
  {
    return true;
  }
  // Hidden as soon as even one condition parameter is hidden itself, or its selected value
  // is not one of its condition values
  for (const QString& conditionParameter : parameter->visibilityConditions.keys())
  {
    QStringList conditionValues = parameter->visibilityConditions.value(conditionParameter);
    QString currentValue = this->planParameter(planNode, conditionParameter);
    if (!conditionValues.contains(currentValue) || !this->isPlanParameterVisible(planNode, conditionParameter))
    {
      return false;
    }
  }
  return true;
}

//-----------------------------------------------------------------------------
QString qSlicerAbstractPlanParameterEngine::planParameterAttributeName(QString name)
{
  return this->m_EngineType + "." + this->name() + "." + name;
}

//-----------------------------------------------------------------------------
QString qSlicerAbstractPlanParameterEngine::planParameter(vtkMRMLRTPlanNode* planNode, QString name)
{
  const char* value = planNode ? planNode->GetAttribute(this->planParameterAttributeName(name).toUtf8().constData()) : nullptr;
  for (const PlanParameterStruct& parameter : this->m_PlanParameters)
  {
    if (parameter.name != name)
    {
      continue;
    }
    // A stored combo box value can be missing from the options when they change, e.g. after switching the radiation mode
    bool isAmongOptions = (parameter.type != ComboBoxParameter || parameter.options.contains(QString::fromUtf8(value)));
    if (value && isAmongOptions)
    {
      return QString::fromUtf8(value);
    }
    return parameter.defaultValue.toString();
  }
  qWarning() << Q_FUNC_INFO << ": Unknown parameter" << name << "of" << this->m_EngineType << this->name();
  return QString();
}

//-----------------------------------------------------------------------------
QVariant qSlicerAbstractPlanParameterEngine::planParameterDefaultValue(QString name, QString invalidValue)
{
  QVariant defaultValue;
  for (const PlanParameterStruct& parameter : this->m_PlanParameters)
  {
    if (parameter.name == name)
    {
      defaultValue = parameter.defaultValue;
    }
  }
  qWarning() << Q_FUNC_INFO << ": Invalid value" << invalidValue << "of parameter" << name << "of"
    << this->m_EngineType << this->name() << ", the default value" << defaultValue.toString() << "is used";
  return defaultValue;
}

//-----------------------------------------------------------------------------
int qSlicerAbstractPlanParameterEngine::integerPlanParameter(vtkMRMLRTPlanNode* planNode, QString name)
{
  QString value = this->planParameter(planNode, name);
  bool ok = false;
  int result = value.toInt(&ok);
  return ok ? result : this->planParameterDefaultValue(name, value).toInt();
}

//-----------------------------------------------------------------------------
double qSlicerAbstractPlanParameterEngine::doublePlanParameter(vtkMRMLRTPlanNode* planNode, QString name)
{
  QString value = this->planParameter(planNode, name);
  bool ok = false;
  double result = value.toDouble(&ok);
  return ok ? result : this->planParameterDefaultValue(name, value).toDouble();
}

//-----------------------------------------------------------------------------
bool qSlicerAbstractPlanParameterEngine::booleanPlanParameter(vtkMRMLRTPlanNode* planNode, QString name)
{
  QString value = this->planParameter(planNode, name).trimmed();
  if (value == "1" || value.compare("true", Qt::CaseInsensitive) == 0)
  {
    return true;
  }
  if (value == "0" || value.compare("false", Qt::CaseInsensitive) == 0)
  {
    return false;
  }
  return this->planParameterDefaultValue(name, value).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::setPlanParameter(vtkMRMLRTPlanNode* planNode, QString name, QVariant value)
{
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid plan node";
    return;
  }
  planNode->SetAttribute(this->planParameterAttributeName(name).toUtf8().constData(), value.toString().toUtf8().constData());
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::setMissingPlanParametersToDefault(vtkMRMLRTPlanNode* planNode)
{
  if (!planNode)
  {
    return;
  }
  for (const PlanParameterStruct& parameter : this->m_PlanParameters)
  {
    const char* value = planNode->GetAttribute(this->planParameterAttributeName(parameter.name).toUtf8().constData());
    // A stored combo box value can be missing from the options when they change, e.g. after switching the radiation mode
    bool isAmongOptions = (parameter.type != ComboBoxParameter || parameter.options.contains(QString::fromUtf8(value)));
    if (!value || !isAmongOptions)
    {
      this->setPlanParameter(planNode, parameter.name, parameter.defaultValue);
    }
  }
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanParameterEngine::removePlanParameters(vtkMRMLRTPlanNode* planNode)
{
  if (!planNode)
  {
    return;
  }
  // Also parameters the engine does not define (anymore)
  std::string prefix = this->planParameterAttributeName(QString()).toStdString();
  for (const std::string& attributeName : planNode->GetAttributeNames())
  {
    if (attributeName.compare(0, prefix.size(), prefix) == 0)
    {
      planNode->RemoveAttribute(attributeName.c_str());
    }
  }
}
