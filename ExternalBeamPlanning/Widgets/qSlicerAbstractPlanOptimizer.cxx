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

// ExternalBeamPlanning includes
#include "qSlicerAbstractPlanOptimizer.h"

// Beams includes
#include "vtkMRMLRTPlanNode.h"

// SlicerRT includes
#include "vtkSlicerRtCommon.h"

// MRML includes
#include <vtkMRMLScene.h>
#include <vtkMRMLScalarVolumeNode.h>
#include <vtkMRMLScalarVolumeDisplayNode.h>
#include <vtkMRMLSubjectHierarchyNode.h>
#include <vtkMRMLSubjectHierarchyConstants.h>
#include <vtkMRMLColorTableNode.h>
#include "vtkMRMLRTObjectiveNode.h"
#include <vtkMRMLSelectionNode.h>

// Slicer includes
#include <qSlicerCoreApplication.h>
#include "vtkSlicerApplicationLogic.h"

// VTK includes
#include <vtkSmartPointer.h>

// Qt includes
#include <QDebug>

//----------------------------------------------------------------------------
double qSlicerAbstractPlanOptimizer::DEFAULT_DOSE_VOLUME_WINDOW_LEVEL_MAXIMUM = 16.0;

//-----------------------------------------------------------------------------
/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
class qSlicerAbstractPlanOptimizerPrivate
{
  Q_DECLARE_PUBLIC(qSlicerAbstractPlanOptimizer);
protected:
  qSlicerAbstractPlanOptimizer* const q_ptr;
public:
  qSlicerAbstractPlanOptimizerPrivate(qSlicerAbstractPlanOptimizer& object);
};

//-----------------------------------------------------------------------------
// qSlicerAbstractPlanOptimizerPrivate methods

//-----------------------------------------------------------------------------
qSlicerAbstractPlanOptimizerPrivate::qSlicerAbstractPlanOptimizerPrivate(qSlicerAbstractPlanOptimizer& object)
  : q_ptr(&object)
{
}

//-----------------------------------------------------------------------------
// qSlicerAbstractPlanOptimizer methods

//----------------------------------------------------------------------------
qSlicerAbstractPlanOptimizer::qSlicerAbstractPlanOptimizer(QObject* parent)
  : Superclass(parent)
  , m_Name(QString())
  , d_ptr( new qSlicerAbstractPlanOptimizerPrivate(*this) )
{
}

//----------------------------------------------------------------------------
qSlicerAbstractPlanOptimizer::~qSlicerAbstractPlanOptimizer() = default;

//----------------------------------------------------------------------------
QString qSlicerAbstractPlanOptimizer::name() const
{
  if (m_Name.isEmpty())
  {
    qCritical() << Q_FUNC_INFO << ": Empty plan optimizer name";
  }
  return this->m_Name;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::setName(QString name)
{
  Q_UNUSED(name);
  qCritical() << Q_FUNC_INFO << ": Cannot set plan optimizer name by method, only in constructor";
}

//-----------------------------------------------------------------------------
bool qSlicerAbstractPlanOptimizer::canCancel() const
{
  return this->m_CanCancel;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::setCanCancel(bool canCancel)
{
  Q_UNUSED(canCancel);
  qCritical() << Q_FUNC_INFO << ": Cannot set canCancel by method, only in constructor";
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::requestCancel()
{
  this->m_CancelRequested = true;
}

//-----------------------------------------------------------------------------
bool qSlicerAbstractPlanOptimizer::isCancelRequested() const
{
  return this->m_CancelRequested;
}

//----------------------------------------------------------------------------
QString qSlicerAbstractPlanOptimizer::optimizePlan(vtkMRMLRTPlanNode* planNode)
{
  if (!planNode)
  {
    QString errorMessage = tr("Invalid Plan Node");
    qCritical() << Q_FUNC_INFO << ": " << errorMessage;
    return errorMessage;
  }

  // Add RT plan to the same branch where the reference volume is
  vtkMRMLScalarVolumeNode* referenceVolumeNode = planNode->GetReferenceVolumeNode();
  if (!referenceVolumeNode)
  {
    QString errorMessage(tr("Unable to access reference volume"));
    qCritical() << Q_FUNC_INFO << ": " << errorMessage;
    return errorMessage;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(planNode->GetScene());
  if (!shNode)
  {
    QString errorMessage(tr("Failed to access subject hierarchy node"));
    qCritical() << Q_FUNC_INFO << ": " << errorMessage;
    return errorMessage;
  }
  vtkIdType referenceVolumeShItemID = shNode->GetItemByDataNode(referenceVolumeNode);
  if (referenceVolumeShItemID)
  {
    vtkIdType planShItemID = planNode->GetPlanSubjectHierarchyItemID();
    if (planShItemID)
    {
      shNode->SetItemParent(planShItemID, shNode->GetItemParent(referenceVolumeShItemID));
    }
    else
    {
      qCritical() << Q_FUNC_INFO << ": Failed to access RT plan subject hierarchy item, although it should always be available";
    }
  }
  else
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access reference volume subject hierarchy item";
  }

  // Get saved objectives
  std::vector<vtkSmartPointer<vtkMRMLRTObjectiveNode>> objectives = this->getSavedObjectiveNodes();

  // Get or create output optimization volume for plan
  vtkMRMLScalarVolumeNode* resultOptimizationVolumeNode = planNode->GetOutputTotalDoseVolumeNode();
  bool resultVolumeCreated = false;
  if (!resultOptimizationVolumeNode)
  {
    resultVolumeCreated = true;
    vtkNew<vtkMRMLScalarVolumeNode> newVolumeNode;
    // Give default name for result node (engine can give it a more meaningful name)
    std::string resultOptimizationNodeName = std::string(planNode->GetName()) + "_Optimization";
    newVolumeNode->SetName(resultOptimizationNodeName.c_str());
    resultOptimizationVolumeNode = newVolumeNode.GetPointer();
    planNode->GetScene()->AddNode(resultOptimizationVolumeNode);
  }
  else
  {
    if (!resultOptimizationVolumeNode->GetScene())
    {
      qCritical() << Q_FUNC_INFO << ": Result optimization volume node is not in the scene. Adding it to the plan's scene.";
      planNode->GetScene()->AddNode(resultOptimizationVolumeNode);
    }
  }

  // Store all parameters in the plan, so the scene records the values used
  this->setMissingParametersToDefault(planNode);

  // Optimize
  QString errorMessage = this->optimizePlanUsingOptimizer(planNode, objectives, resultOptimizationVolumeNode);

  if (errorMessage.isEmpty())
  {
    // Add result optimized dose volume to plan
    this->addResultOptimizedDose(resultOptimizationVolumeNode, planNode);
  }
  else if (resultVolumeCreated)
  {
    // No result (failed or stopped too early), so don't leave an empty dose volume in the scene
    planNode->GetScene()->RemoveNode(resultOptimizationVolumeNode);
  }
  return errorMessage;
}

//----------------------------------------------------------------------------
std::vector<qSlicerAbstractPlanOptimizer::ObjectiveStruct> qSlicerAbstractPlanOptimizer::getAvailableObjectives()
{
  return this->availableObjectives;
}

//----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::setAvailableObjectives()
{
  qCritical() << Q_FUNC_INFO << ": no available Objectives ";
}

//----------------------------------------------------------------------------
std::vector<vtkSmartPointer<vtkMRMLRTObjectiveNode>> qSlicerAbstractPlanOptimizer::getSavedObjectiveNodes()
{
  return this->savedObjectiveNodes;
}

//----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::saveObjectiveNodeInOptimizer(vtkSmartPointer<vtkMRMLRTObjectiveNode> objectiveNode)
{
  this->savedObjectiveNodes.push_back(objectiveNode);
}

//----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::removeAllObjectiveNodes()
{
  this->savedObjectiveNodes.clear();
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::addResultOptimizedDose(vtkMRMLScalarVolumeNode* resultOptimizedDose, vtkMRMLRTPlanNode* planNode, bool replace/*=true*/)
{
  if (!resultOptimizedDose)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid result dose";
    return;
  }
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid plan node";
    return;
  }
  vtkMRMLScalarVolumeNode* referenceVolumeNode = planNode->GetReferenceVolumeNode();
  if (!referenceVolumeNode)
  {
    qCritical() << Q_FUNC_INFO << ": " << "Unable to access reference volume";
    return;
  }
  vtkMRMLScene* scene = planNode->GetScene();
  if (!scene)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid MRML scene";
    return;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(scene);
  if (!shNode)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access subject hierarchy node";
    return;
  }

  // Set optimized dose volume attribute so that it is identified as dose
  resultOptimizedDose->SetAttribute(vtkSlicerRtCommon::DICOMRTIMPORT_DOSE_VOLUME_IDENTIFIER_ATTRIBUTE_NAME.c_str(), "1");

  // Subject hierarchy related operations
  vtkIdType planShItemID = shNode->GetItemByDataNode(planNode);
  if (planShItemID)
  {
    // Add result under plan in subject hierarchy
    shNode->CreateItem(planShItemID, resultOptimizedDose);

    // Set dose unit value to Gy if plan optimizer did not set it already (potentially to other unit)
    vtkIdType studyItemID = shNode->GetItemAncestorAtLevel(planShItemID, vtkMRMLSubjectHierarchyConstants::GetDICOMLevelStudy());
    if (!studyItemID)
    {
      qWarning() << Q_FUNC_INFO << ": Unable to find study item that contains the plan! Creating a study item and adding the reference dose and the plan under it is necessary in order for dose evaluation steps to work properly";
    }
    else if (shNode->GetItemAttribute(studyItemID, vtkSlicerRtCommon::DICOMRTIMPORT_DOSE_UNIT_NAME_ATTRIBUTE_NAME).empty())
    {
      shNode->SetItemAttribute(studyItemID, vtkSlicerRtCommon::DICOMRTIMPORT_DOSE_UNIT_NAME_ATTRIBUTE_NAME, "Gy");
    }
  }

  resultOptimizedDose->CreateDefaultDisplayNodes(); // Make sure display node is present
  if (resultOptimizedDose->GetDisplayNode())
  {
    vtkMRMLScalarVolumeDisplayNode* doseScalarVolumeDisplayNode = vtkMRMLScalarVolumeDisplayNode::SafeDownCast(resultOptimizedDose->GetVolumeDisplayNode());

    doseScalarVolumeDisplayNode->SetAndObserveColorNodeID("vtkMRMLColorTableNodeDose_ColorTable_Relative");

    // Set window level based on prescription dose
    double rxDose = planNode->GetRxDose();
    doseScalarVolumeDisplayNode->AutoWindowLevelOn();

    // Set threshold to hide very low dose values
    doseScalarVolumeDisplayNode->SetLowerThreshold(0.05 * rxDose);
    doseScalarVolumeDisplayNode->ApplyThresholdOn();
  }
  else
  {
    qWarning() << Q_FUNC_INFO << ": Display node is not available for dose volume node. The default color table will be used.";
  }

  // Show result optimized dose in foreground
  vtkMRMLSelectionNode* selectionNode = qSlicerCoreApplication::application()->applicationLogic()->GetSelectionNode();
  if (selectionNode)
  {
    // Make sure reference volume is shown in background and result optimized dose in foreground
    selectionNode->SetReferenceActiveVolumeID(referenceVolumeNode->GetID());
    selectionNode->SetReferenceSecondaryVolumeID(resultOptimizedDose->GetID());
    qSlicerCoreApplication::application()->applicationLogic()->PropagateVolumeSelection(0);

    // Set opacity so that volume is visible
    vtkMRMLSliceCompositeNode* compositeNode = nullptr;
    int numberOfCompositeNodes = planNode->GetScene()->GetNumberOfNodesByClass("vtkMRMLSliceCompositeNode");
    for (int i = 0; i < numberOfCompositeNodes; i++)
    {
      compositeNode = vtkMRMLSliceCompositeNode::SafeDownCast(planNode->GetScene()->GetNthNodeByClass(i, "vtkMRMLSliceCompositeNode"));
      if (compositeNode && compositeNode->GetForegroundOpacity() == 0.0)
      {
        compositeNode->SetForegroundOpacity(0.5);
      }
    }
  }
}

//-----------------------------------------------------------------------------
QList<qSlicerAbstractPlanOptimizer::ParameterStruct> qSlicerAbstractPlanOptimizer::parameters() const
{
  return this->m_Parameters;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::addParameter(const ParameterStruct& parameter)
{
  for (int i = 0; i < this->m_Parameters.size(); ++i)
  {
    if (this->m_Parameters[i].name == parameter.name)
    {
      this->m_Parameters[i] = parameter;
      return;
    }
  }
  this->m_Parameters << parameter;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::addParameterSpinBox(QString name, QString label, QString tooltip,
  double minimumValue, double maximumValue, double defaultValue, double stepSize, int precision)
{
  ParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = SpinBoxParameter;
  parameter.minimumValue = minimumValue;
  parameter.maximumValue = maximumValue;
  parameter.stepSize = stepSize;
  parameter.precision = precision;
  parameter.defaultValue = (precision == 0 ? QVariant(qRound(defaultValue)) : QVariant(defaultValue));
  this->addParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::addParameterNumber(QString name, QString label, QString tooltip, double defaultValue)
{
  ParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = NumberParameter;
  parameter.defaultValue = defaultValue;
  this->addParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::addParameterComboBox(QString name, QString label, QString tooltip,
  QStringList options, QString defaultOption)
{
  ParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = ComboBoxParameter;
  parameter.options = options;
  parameter.defaultValue = defaultOption;
  this->addParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::addParameterCheckBox(QString name, QString label, QString tooltip, bool defaultValue)
{
  ParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = CheckBoxParameter;
  parameter.defaultValue = defaultValue;
  this->addParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::addParameterLineEdit(QString name, QString label, QString tooltip, QString defaultValue)
{
  ParameterStruct parameter;
  parameter.name = name;
  parameter.label = label;
  parameter.tooltip = tooltip;
  parameter.type = LineEditParameter;
  parameter.defaultValue = defaultValue;
  this->addParameter(parameter);
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::updateParameters()
{
}

//-----------------------------------------------------------------------------
qSlicerAbstractPlanOptimizer::ParameterStruct* qSlicerAbstractPlanOptimizer::findParameter(QString name)
{
  for (ParameterStruct& parameter : this->m_Parameters)
  {
    if (parameter.name == name)
    {
      return &parameter;
    }
  }
  qWarning() << Q_FUNC_INFO << ": Unknown parameter" << name << "of plan optimizer" << this->name();
  return nullptr;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::setParameterVisibility(QString name, QString controllingParameter, QStringList conditionValues)
{
  ParameterStruct* parameter = this->findParameter(name);
  if (!parameter || !this->findParameter(controllingParameter))
  {
    return;
  }
  // Parameters depending on each other would hide each other endlessly
  if (controllingParameter == name || this->visibilityDependsOn(controllingParameter, name))
  {
    qWarning() << Q_FUNC_INFO << ": Visibility of parameter" << name << "cannot depend on" << controllingParameter
      << "of plan optimizer" << this->name() << ", as it would depend on itself";
    return;
  }
  parameter->visibilityConditions[controllingParameter] = conditionValues;
}

//-----------------------------------------------------------------------------
bool qSlicerAbstractPlanOptimizer::visibilityDependsOn(QString name, QString controllingParameter)
{
  ParameterStruct* parameter = this->findParameter(name);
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
void qSlicerAbstractPlanOptimizer::setParameterComboBoxOptions(QString name, QStringList options)
{
  ParameterStruct* parameter = this->findParameter(name);
  if (!parameter)
  {
    return;
  }
  if (parameter->type != ComboBoxParameter)
  {
    qWarning() << Q_FUNC_INFO << ": Parameter" << name << "of plan optimizer" << this->name() << "is not a combo box";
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
bool qSlicerAbstractPlanOptimizer::isParameterVisible(vtkMRMLRTPlanNode* planNode, QString name)
{
  ParameterStruct* parameter = this->findParameter(name);
  if (!parameter)
  {
    return true;
  }
  // Hidden as soon as even one condition parameter is hidden itself, or its selected value
  // is not one of its condition values
  for (const QString& conditionParameter : parameter->visibilityConditions.keys())
  {
    QStringList conditionValues = parameter->visibilityConditions.value(conditionParameter);
    QString currentValue = this->parameter(planNode, conditionParameter);
    if (!conditionValues.contains(currentValue) || !this->isParameterVisible(planNode, conditionParameter))
    {
      return false;
    }
  }
  return true;
}

//-----------------------------------------------------------------------------
QString qSlicerAbstractPlanOptimizer::parameterAttributeName(QString name)
{
  return this->name() + "." + name;
}

//-----------------------------------------------------------------------------
QString qSlicerAbstractPlanOptimizer::parameter(vtkMRMLRTPlanNode* planNode, QString name)
{
  const char* value = planNode ? planNode->GetAttribute(this->parameterAttributeName(name).toUtf8().constData()) : nullptr;
  if (value)
  {
    return QString::fromUtf8(value);
  }
  for (const ParameterStruct& parameter : this->m_Parameters)
  {
    if (parameter.name == name)
    {
      return parameter.defaultValue.toString();
    }
  }
  qWarning() << Q_FUNC_INFO << ": Unknown parameter" << name << "of plan optimizer" << this->name();
  return QString();
}

//-----------------------------------------------------------------------------
QVariant qSlicerAbstractPlanOptimizer::parameterDefaultValue(QString name, QString invalidValue)
{
  QVariant defaultValue;
  for (const ParameterStruct& parameter : this->m_Parameters)
  {
    if (parameter.name == name)
    {
      defaultValue = parameter.defaultValue;
    }
  }
  qWarning() << Q_FUNC_INFO << ": Invalid value" << invalidValue << "of parameter" << name << "of plan optimizer"
    << this->name() << ", the default value" << defaultValue.toString() << "is used";
  return defaultValue;
}

//-----------------------------------------------------------------------------
int qSlicerAbstractPlanOptimizer::integerParameter(vtkMRMLRTPlanNode* planNode, QString name)
{
  QString value = this->parameter(planNode, name);
  bool ok = false;
  int result = value.toInt(&ok);
  return ok ? result : this->parameterDefaultValue(name, value).toInt();
}

//-----------------------------------------------------------------------------
double qSlicerAbstractPlanOptimizer::doubleParameter(vtkMRMLRTPlanNode* planNode, QString name)
{
  QString value = this->parameter(planNode, name);
  bool ok = false;
  double result = value.toDouble(&ok);
  return ok ? result : this->parameterDefaultValue(name, value).toDouble();
}

//-----------------------------------------------------------------------------
bool qSlicerAbstractPlanOptimizer::booleanParameter(vtkMRMLRTPlanNode* planNode, QString name)
{
  QString value = this->parameter(planNode, name).trimmed();
  if (value == "1" || value.compare("true", Qt::CaseInsensitive) == 0)
  {
    return true;
  }
  if (value == "0" || value.compare("false", Qt::CaseInsensitive) == 0)
  {
    return false;
  }
  return this->parameterDefaultValue(name, value).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::setParameter(vtkMRMLRTPlanNode* planNode, QString name, QVariant value)
{
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid plan node";
    return;
  }
  planNode->SetAttribute(this->parameterAttributeName(name).toUtf8().constData(), value.toString().toUtf8().constData());
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::setMissingParametersToDefault(vtkMRMLRTPlanNode* planNode)
{
  if (!planNode)
  {
    return;
  }
  for (const ParameterStruct& parameter : this->m_Parameters)
  {
    if (!planNode->GetAttribute(this->parameterAttributeName(parameter.name).toUtf8().constData()))
    {
      this->setParameter(planNode, parameter.name, parameter.defaultValue);
    }
  }
}

//-----------------------------------------------------------------------------
void qSlicerAbstractPlanOptimizer::removeParameters(vtkMRMLRTPlanNode* planNode)
{
  if (!planNode)
  {
    return;
  }
  // Also parameters the optimizer does not define (anymore)
  std::string prefix = this->parameterAttributeName(QString()).toStdString();
  for (const std::string& attributeName : planNode->GetAttributeNames())
  {
    if (attributeName.compare(0, prefix.size(), prefix) == 0)
    {
      planNode->RemoveAttribute(attributeName.c_str());
    }
  }
}
