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

// SlicerQt includes
#include "qSlicerExternalBeamPlanningModuleWidget.h"
#include "ui_qSlicerExternalBeamPlanningModule.h"

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerLayoutManager.h>
#include <qSlicerCoreApplication.h>
#include <qSlicerModuleManager.h>
#include <qSlicerAbstractCoreModule.h>

// Segmentations includes
#include "vtkMRMLSegmentationNode.h"

// SlicerRT includes
#include "vtkSlicerRtCommon.h"

// Beams includes
#include "vtkMRMLRTBeamNode.h"
#include "vtkMRMLRTPlanNode.h"
#include "vtkSlicerBeamsModuleLogic.h"

// ExternalBeamPlanning MRML and logic includes
#include "vtkMRMLRTObjectiveNode.h"
#include "vtkSlicerExternalBeamPlanningModuleLogic.h"

// ExternalBeamPlanning Widgets includes
#include "qSlicerAbstractDoseEngine.h"
#include "qSlicerAbstractLeafSequencer.h"
#include "qSlicerAbstractObjective.h"
#include "qSlicerAbstractPlanOptimizer.h"
#include "qSlicerDoseEngineLogic.h"
#include "qSlicerDoseEnginePluginHandler.h"
#include "qSlicerLeafSequencerPluginHandler.h"
#include "qSlicerLeafSequencerLogic.h"
#include "qSlicerMockDoseEngine.h"
#include "qSlicerMockPlanOptimizer.h"
#if defined(EXTENSION_BUILDS_IPOPT)
#include "qSlicerIpoptOptimizer.h"
#endif
#include "qSlicerObjectiveLogic.h"
#include "qSlicerObjectivePluginHandler.h"
#include "qSlicerPlanOptimizerLogic.h"
#include "qSlicerPlanOptimizerPluginHandler.h"

// MRML includes
#include <vtkMRMLScalarVolumeNode.h>
#include <vtkMRMLMarkupsFiducialNode.h>
#include <vtkMRMLLayoutNode.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLSubjectHierarchyConstants.h>
#include <vtkMRMLSubjectHierarchyNode.h>

// VTK includes
#include <vtkSmartPointer.h>
#include <vtkCollection.h>

// CTK includes
#include <ctkMessageBox.h>

// Qt includes
#include <QCheckBox>
#include <QDebug>
#include <QDoubleSpinBox>
#include <QDoubleValidator>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QItemSelection>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPointer>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QDir>

// PythonQt includes
#include "PythonQt.h"

//-----------------------------------------------------------------------------
/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
class qSlicerExternalBeamPlanningModuleWidgetPrivate: public Ui_qSlicerExternalBeamPlanningModule
{
  Q_DECLARE_PUBLIC(qSlicerExternalBeamPlanningModuleWidget);
protected:
  qSlicerExternalBeamPlanningModuleWidget* const q_ptr;
public:
  qSlicerExternalBeamPlanningModuleWidgetPrivate(qSlicerExternalBeamPlanningModuleWidget& object);
  ~qSlicerExternalBeamPlanningModuleWidgetPrivate();
  vtkSlicerExternalBeamPlanningModuleLogic* logic() const;
  /// Disable the pyRadPlan dose engine and optimizer items if pyRadPlan is not installed
  void updatePyRadPlanComboBoxItems();

  /// Settings section generated from the plan parameters of an engine (dose engine or optimizer)
  struct PlanSettingsSection
  {
    ctkCollapsibleButton* CollapsibleButton = nullptr;
    QFormLayout* FormLayout = nullptr;
    /// Name of the engine and its parameters shown in the section
    QStringList ParameterNames;
    /// Widgets of the parameters by parameter name
    QMap<QString, QWidget*> ParameterWidgets;
  };
  /// Show the plan parameters of an engine in a settings section, with the values of the plan.
  /// The tooltip is shown on the section if the engine has no parameters.
  void updatePlanSettingsSection(PlanSettingsSection& section, qSlicerAbstractPlanParameterEngine* engine,
    vtkMRMLRTPlanNode* planNode, QString noSettingsToolTip);
  /// Show only the settings that apply to the values of the plan, e.g. of the selected solver
  void updatePlanParameterVisibility(PlanSettingsSection& section, qSlicerAbstractPlanParameterEngine* engine,
    vtkMRMLRTPlanNode* planNode);
public:
  /// Using this flag prevents overriding the parameter set node contents when the
  ///   QMRMLCombobox selects the first instance of the specified node type when initializing
  bool ModuleWindowInitialized;
  /// Flag to check the pyRadPlan installation only once per session
  bool PyRadPlanInstallationChecked;
  /// False if pyRadPlan is not installed, then its dose engine and optimizer are disabled
  bool PyRadPlanAvailable;
  /// Dose engine logic for dose calculation related functions
  qSlicerDoseEngineLogic* DoseEngineLogic;
  /// Optimization engine logic for optimization related functions
  qSlicerPlanOptimizerLogic* PlanOptimizerLogic;
  /// Leaf sequencer logic for leaf sequencing related functions
  qSlicerLeafSequencerLogic* LeafSequencerLogic;
  /// Dose engine of the running dose calculation, null if none is running
  QPointer<qSlicerAbstractDoseEngine> RunningDoseEngine;
  /// Optimizer of the running optimization, null if none is running
  QPointer<qSlicerAbstractPlanOptimizer> RunningPlanOptimizer;
  /// Leaf sequencer of the running sequencing, null if none is running
  QPointer<qSlicerAbstractLeafSequencer> RunningLeafSequencer;
  /// Widgets disabled while a calculation is running, enabled again when it is finished
  QList<QPointer<QWidget>> WidgetsDisabledWhileRunning;
  /// Settings of the plan's dose engine
  PlanSettingsSection DoseEngineSettings;
  /// Settings of the plan's optimizer
  PlanSettingsSection OptimizerSettings;
  /// Settings of the plan's leaf sequencer
  PlanSettingsSection LeafSequencerSettings;

  /// Whether a dose calculation, optimization or leaf sequencing is running
  bool isCalculationRunning() const { return this->RunningDoseEngine || this->RunningPlanOptimizer || this->RunningLeafSequencer; }
};

//-----------------------------------------------------------------------------
// qSlicerExternalBeamPlanningModuleWidgetPrivate methods

//-----------------------------------------------------------------------------
qSlicerExternalBeamPlanningModuleWidgetPrivate::qSlicerExternalBeamPlanningModuleWidgetPrivate(qSlicerExternalBeamPlanningModuleWidget& object)
  : q_ptr(&object)
  , ModuleWindowInitialized(false)
  , PyRadPlanInstallationChecked(false)
  , PyRadPlanAvailable(true)
  , DoseEngineLogic(nullptr)
  , PlanOptimizerLogic(nullptr)
  , LeafSequencerLogic(nullptr)
{
  this->DoseEngineLogic = new qSlicerDoseEngineLogic(&object);
  this->PlanOptimizerLogic = new qSlicerPlanOptimizerLogic(&object);
  this->LeafSequencerLogic = new qSlicerLeafSequencerLogic(&object);
}

//-----------------------------------------------------------------------------
qSlicerExternalBeamPlanningModuleWidgetPrivate::~qSlicerExternalBeamPlanningModuleWidgetPrivate()
{
  if (this->DoseEngineLogic)
  {
    delete this->DoseEngineLogic;
    this->DoseEngineLogic = nullptr;
  }
  if (this->PlanOptimizerLogic)
  {
    delete this->PlanOptimizerLogic;
    this->PlanOptimizerLogic = nullptr;
  }
  if (this->LeafSequencerLogic)
  {
    delete this->LeafSequencerLogic;
    this->LeafSequencerLogic = nullptr;
  }
}

//-----------------------------------------------------------------------------
vtkSlicerExternalBeamPlanningModuleLogic* qSlicerExternalBeamPlanningModuleWidgetPrivate::logic() const
{
  Q_Q(const qSlicerExternalBeamPlanningModuleWidget);
  return vtkSlicerExternalBeamPlanningModuleLogic::SafeDownCast(q->logic());
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidgetPrivate::updatePyRadPlanComboBoxItems()
{
  Q_Q(qSlicerExternalBeamPlanningModuleWidget);

  // The pyRadPlan dose engine and optimizer have the same name
  const QString pyRadPlanName("pyRadPlan");
  QString toolTip = this->PyRadPlanAvailable ? QString()
    : q->tr("pyRadPlan is not installed. To use it, install it in the Python console with "
      "slicer.util.pip_install('pyRadPlan==0.9.0') and restart Slicer.");
  for (QComboBox* comboBox : { this->comboBox_DoseEngine, this->comboBox_PlanOptimizer })
  {
    QStandardItemModel* model = qobject_cast<QStandardItemModel*>(comboBox->model());
    int index = comboBox->findText(pyRadPlanName);
    if (!model || index < 0)
    {
      continue;
    }
    QStandardItem* item = model->item(index);
    item->setEnabled(this->PyRadPlanAvailable);
    item->setToolTip(toolTip);
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidgetPrivate::updatePlanSettingsSection(PlanSettingsSection& section,
  qSlicerAbstractPlanParameterEngine* engine, vtkMRMLRTPlanNode* planNode, QString noSettingsToolTip)
{
  Q_Q(qSlicerExternalBeamPlanningModuleWidget);

  // Let the engine update its parameters for the plan, e.g. options that depend on the radiation mode.
  // Done when the settings are shown, not at startup, so only users of an engine wait for slow options.
  bool parametersUpdated = engine && planNode && engine->updatePlanParameters(planNode);
  QList<qSlicerAbstractPlanParameterEngine::PlanParameterStruct> parameters = engine ? engine->planParameters()
    : QList<qSlicerAbstractPlanParameterEngine::PlanParameterStruct>();
  // Create the widgets when another engine is selected or its parameters were updated
  QStringList parameterNames = QStringList(engine ? engine->name() : QString());
  for (const qSlicerAbstractPlanParameterEngine::PlanParameterStruct& parameter : parameters)
  {
    parameterNames << parameter.name;
  }
  if (parameterNames != section.ParameterNames || parametersUpdated)
  {
    section.ParameterNames = parameterNames;

    // Always shown, but disabled for engines without settings
    section.CollapsibleButton->setEnabled(!parameters.isEmpty());
    if (parameters.isEmpty())
    {
      section.CollapsibleButton->setCollapsed(true);
    }

    section.ParameterWidgets.clear();
    while (section.FormLayout->rowCount() > 0)
    {
      section.FormLayout->removeRow(0);
    }
    for (const qSlicerAbstractPlanParameterEngine::PlanParameterStruct& parameter : parameters)
    {
      QWidget* widget = nullptr;
      switch (parameter.type)
      {
        case qSlicerAbstractPlanParameterEngine::SpinBoxParameter:
          if (parameter.precision == 0)
          {
            QSpinBox* spinBox = new QSpinBox();
            spinBox->setRange(qRound(parameter.minimumValue), qRound(parameter.maximumValue));
            spinBox->setSingleStep(qMax(1, qRound(parameter.stepSize)));
            QObject::connect(spinBox, SIGNAL(valueChanged(int)), q, SLOT(planParameterChanged()));
            widget = spinBox;
          }
          else
          {
            QDoubleSpinBox* spinBox = new QDoubleSpinBox();
            spinBox->setDecimals(parameter.precision);
            spinBox->setRange(parameter.minimumValue, parameter.maximumValue);
            spinBox->setSingleStep(parameter.stepSize);
            QObject::connect(spinBox, SIGNAL(valueChanged(double)), q, SLOT(planParameterChanged()));
            widget = spinBox;
          }
          break;
        case qSlicerAbstractPlanParameterEngine::NumberParameter:
        case qSlicerAbstractPlanParameterEngine::LineEditParameter:
        {
          QLineEdit* lineEdit = new QLineEdit();
          if (parameter.type == qSlicerAbstractPlanParameterEngine::NumberParameter)
          {
            QDoubleValidator* validator = new QDoubleValidator(lineEdit);
            validator->setNotation(QDoubleValidator::ScientificNotation);
            validator->setLocale(QLocale::c());
            lineEdit->setValidator(validator);
          }
          QObject::connect(lineEdit, SIGNAL(editingFinished()), q, SLOT(planParameterChanged()));
          widget = lineEdit;
          break;
        }
        case qSlicerAbstractPlanParameterEngine::ComboBoxParameter:
        {
          QComboBox* comboBox = new QComboBox();
          comboBox->addItems(parameter.options);
          QObject::connect(comboBox, SIGNAL(currentIndexChanged(int)), q, SLOT(planParameterChanged()));
          widget = comboBox;
          break;
        }
        case qSlicerAbstractPlanParameterEngine::CheckBoxParameter:
        {
          QCheckBox* checkBox = new QCheckBox();
          QObject::connect(checkBox, SIGNAL(toggled(bool)), q, SLOT(planParameterChanged()));
          widget = checkBox;
          break;
        }
      }
      widget->setToolTip(parameter.tooltip);
      QLabel* label = new QLabel(parameter.label);
      label->setToolTip(parameter.tooltip);
      section.FormLayout->addRow(label, widget);
      section.ParameterWidgets[parameter.name] = widget;
    }
  }

  section.CollapsibleButton->setToolTip(parameters.isEmpty() ? noSettingsToolTip : QString());

  // Store all parameters in the plan, then show its values
  if (engine && planNode)
  {
    planNode->DisableModifiedEventOn();
    engine->setMissingPlanParametersToDefault(planNode);
    planNode->DisableModifiedEventOff();
  }
  for (const qSlicerAbstractPlanParameterEngine::PlanParameterStruct& parameter : parameters)
  {
    QWidget* widget = section.ParameterWidgets.value(parameter.name);
    QString value = engine->planParameter(planNode, parameter.name);
    const QSignalBlocker blocker(widget);
    if (QSpinBox* spinBox = qobject_cast<QSpinBox*>(widget))
    {
      spinBox->setValue(value.toInt());
    }
    else if (QDoubleSpinBox* doubleSpinBox = qobject_cast<QDoubleSpinBox*>(widget))
    {
      doubleSpinBox->setValue(value.toDouble());
    }
    else if (QLineEdit* lineEdit = qobject_cast<QLineEdit*>(widget))
    {
      lineEdit->setText(value);
    }
    else if (QComboBox* comboBox = qobject_cast<QComboBox*>(widget))
    {
      comboBox->setCurrentIndex(comboBox->findText(value));
    }
    else if (QCheckBox* checkBox = qobject_cast<QCheckBox*>(widget))
    {
      checkBox->setChecked(engine->booleanPlanParameter(planNode, parameter.name));
    }
  }
  this->updatePlanParameterVisibility(section, engine, planNode);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidgetPrivate::updatePlanParameterVisibility(PlanSettingsSection& section,
  qSlicerAbstractPlanParameterEngine* engine, vtkMRMLRTPlanNode* planNode)
{
  if (!engine)
  {
    return;
  }
  for (const qSlicerAbstractPlanParameterEngine::PlanParameterStruct& parameter : engine->planParameters())
  {
    QWidget* widget = section.ParameterWidgets.value(parameter.name);
    if (!widget)
    {
      continue;
    }
    bool visible = engine->isPlanParameterVisible(planNode, parameter.name);
    widget->setVisible(visible);
    if (QWidget* label = section.FormLayout->labelForField(widget))
    {
      label->setVisible(visible);
    }
  }
}

//-----------------------------------------------------------------------------
// qSlicerExternalBeamPlanningModuleWidget methods

//-----------------------------------------------------------------------------
qSlicerExternalBeamPlanningModuleWidget::qSlicerExternalBeamPlanningModuleWidget(QWidget* _parent)
  : Superclass( _parent )
  , d_ptr( new qSlicerExternalBeamPlanningModuleWidgetPrivate(*this) )
{
}

//-----------------------------------------------------------------------------
qSlicerExternalBeamPlanningModuleWidget::~qSlicerExternalBeamPlanningModuleWidget() = default;

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::setMRMLScene(vtkMRMLScene* scene)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  this->Superclass::setMRMLScene(scene);

  qvtkReconnect( d->logic(), scene, vtkMRMLScene::EndImportEvent, this, SLOT(onSceneImportedEvent()) );

  // Set scene to dose engine logic
  d->DoseEngineLogic->setMRMLScene(scene);

  // Set scene to optimization engine logic
  d->PlanOptimizerLogic->setMRMLScene(scene);

  // Find a plan node and select it if there is one in the scene
  if (scene && d->MRMLNodeComboBox_RtPlan->currentNode())
  {
    vtkMRMLNode* node = scene->GetNthNodeByClass(0, "vtkMRMLRTPlanNode");
    if (node)
    {
      this->setPlanNode(node);
    }
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::onSceneImportedEvent()
{
  this->onEnter();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::enter()
{
  //
  // Register dose engines and optimizers if not already done.
  // This needs to happen before onEnter(), which populates the dose engine and plan optimizer
  // combo boxes from the registered lists; otherwise the first time this module is entered, the
  // combo boxes are populated before any engine has been registered and appear empty until the
  // module is entered a second time.
  //

  // Inline function for determining if a dose engine is already registered by class name
  auto isDoseEngineRegistered = [](const QString& className) -> bool
    {
      QList<qSlicerAbstractDoseEngine*> registeredEngines = qSlicerDoseEnginePluginHandler::instance()->registeredDoseEngines();
      for (qSlicerAbstractDoseEngine* engine : registeredEngines)
      {
        if (engine->metaObject()->className() == className)
        {
          return true;
        }
      }
      return false;
    };
  // Register built-in C++ dose engines
  if (!isDoseEngineRegistered("qSlicerMockDoseEngine"))
  {
    qSlicerDoseEnginePluginHandler::instance()->registerDoseEngine(new qSlicerMockDoseEngine());
  }

  // Python engines
  // (otherwise it would be the responsibility of the module that embeds the dose engine)
  PythonQt::init();
  PythonQtObjectPtr context = PythonQt::self()->getMainModule();
  context.evalScript( QString(
    "from DoseEngines import * \n"
    "import qSlicerExternalBeamPlanningModuleWidgetsPythonQt as engines \n"
    "import traceback \n"
    "import logging \n"
    "try: \n"
    "  slicer.modules.doseEngineNames \n"
    "except AttributeError: \n"
    "  slicer.modules.doseEngineNames = [] \n"
    "for engineName in slicer.modules.doseEngineNames: \n"
    "  try: \n"
    "    exec(\"{0}Instance = engines.qSlicerScriptedDoseEngine(None); {0}Instance.setPythonSource({0}.__file__.replace('\\\\\\\\','/')); {0}Instance.self().register()\".format(engineName)) \n"
    "  except Exception: \n"
    "    logging.error(traceback.format_exc()) \n") );

  // Register the Beams module's beam parameters tab widget to the dose engines
  qSlicerAbstractDoseEngine::registerBeamParametersTabWidget(qSlicerAbstractDoseEngine::beamParametersTabWidgetFromBeamsModule());

  // Register optimizers
  qSlicerPlanOptimizerPluginHandler::instance()->registerPlanOptimizer(new qSlicerMockPlanOptimizer());
#if defined(EXTENSION_BUILDS_IPOPT)
  qSlicerPlanOptimizerPluginHandler::instance()->registerPlanOptimizer(new qSlicerIpoptOptimizer());
#endif

  // Python optimizers
  // (otherwise it would be the responsibility of the module that embeds the plan optimizer)
  context.evalScript( QString(
    "from PlanOptimizers import * \n"
    "import qSlicerExternalBeamPlanningModuleWidgetsPythonQt as optimizers \n"
    "import traceback \n"
    "import logging \n"
    "try: \n"
    "  slicer.modules.planOptimizerNames \n"
    "except AttributeError: \n"
    "  slicer.modules.planOptimizerNames=[] \n"
    "for optimizerName in slicer.modules.planOptimizerNames: \n"
    "  try: \n"
    "    exec(\"{0}Instance = optimizers.qSlicerScriptedPlanOptimizer(None); {0}Instance.setPythonSource({0}.__file__.replace('\\\\\\\\','/')); {0}Instance.self().register()\".format(optimizerName)) \n"
    "  except Exception: \n"
    "    logging.error(traceback.format_exc()) \n") );

  // Python leaf sequencers
  context.evalScript( QString(
    "from LeafSequencers import * \n"
    "import qSlicerExternalBeamPlanningModuleWidgetsPythonQt as sequencers \n"
    "import traceback \n"
    "import logging \n"
    "try: \n"
    "  slicer.modules.leafSequencerNames \n"
    "except AttributeError: \n"
    "  slicer.modules.leafSequencerNames = [] \n"
    "for sequencerName in slicer.modules.leafSequencerNames: \n"
    "  try: \n"
    "    exec(\"{0}Instance = sequencers.qSlicerScriptedLeafSequencer(None); {0}Instance.setPythonSource({0}.__file__.replace('\\\\\\\\','/')); {0}Instance.self().register()\".format(sequencerName)) \n"
    "  except Exception: \n"
    "    logging.error(traceback.format_exc()) \n") );

  this->onEnter();
  this->Superclass::enter();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::onEnter()
{
  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (d->logic() == nullptr)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid logic";
    return;
  }

  // Select RT plan node
  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (planNode == nullptr)
  {
    // Try to find one in the scene
    vtkMRMLNode* node = this->mrmlScene()->GetNthNodeByClass(0, "vtkMRMLRTPlanNode");
    if (node)
    {
      planNode = vtkMRMLRTPlanNode::SafeDownCast(node);
    }
  }

  // Update UI from plan node
  this->updateWidgetFromMRML();

  // This is not used?
  d->ModuleWindowInitialized = true;

  // Check pyRadPlan installation and offer to install it, only once per session
  if (d->PyRadPlanInstallationChecked)
  {
    return;
  }
  d->PyRadPlanInstallationChecked = true;

  PythonQt::init();
  PythonQtObjectPtr context = PythonQt::self()->getMainModule();
  context.evalScript(QString(
    "_ebpPyRadPlanAvailable = False\n"
    "try:\n"
    " import pyRadPlan\n"
    //TODO: Require pyRadPlan 0.11 once it is released (any version is accepted while developing with pyRadPlan develop)
    //" assert pyRadPlan.__version__ == '0.9.0'\n"
    " _ebpPyRadPlanAvailable = True\n"
    "except (ImportError, AttributeError, AssertionError):\n"
    " pass\n"));
  d->PyRadPlanAvailable = context.getVariable("_ebpPyRadPlanAvailable").toBool();
  context.removeVariable("_ebpPyRadPlanAvailable");
  d->updatePyRadPlanComboBoxItems();

  // No dialog in testing mode, as it would block the tests
  if (d->PyRadPlanAvailable || qSlicerCoreApplication::testAttribute(qSlicerCoreApplication::AA_EnableTesting))
  {
    return;
  }

  // If the user cancels with "Don't show this message again" checked, the choice is stored in the
  // application settings and the dialog is not shown again. Choosing OK is never stored.
  ctkMessageBox installMessageBox(this);
  installMessageBox.setWindowTitle(tr("Install pyRadPlan"));
  installMessageBox.setIcon(QMessageBox::Question);
  installMessageBox.setText(tr("The pyRadPlan dose engine and optimizer require pyRadPlan (version 0.9.0).\n"
    "Click OK to install it now. Slicer will automatically restart.\n\n"
    "If you cancel, the pyRadPlan dose engine and optimizer are disabled."));
  installMessageBox.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
  installMessageBox.setDontShowAgainSettingsKey("ExternalBeamPlanning/DontAskToInstallPyRadPlan");
  installMessageBox.setDontShowAgainButtonRoles({ QMessageBox::RejectRole });
  if (installMessageBox.checkBox())
  {
    installMessageBox.checkBox()->setText(tr("Don't show this message again"));
  }
  if (installMessageBox.exec() == QMessageBox::Ok)
  {
    context.evalScript(QString(
      "slicer.util.pip_install('pyRadPlan==0.9.0')\n"
      "slicer.app.restart()\n"));
  }
  else
  {
    qWarning() << "pyRadPlan 0.9.0 is not installed, so the pyRadPlan dose engine and optimizer are disabled. "
      "To use them, install it in the Python console with slicer.util.pip_install('pyRadPlan==0.9.0') and restart Slicer.";
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::setup()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);
  d->setupUi(this);
  this->Superclass::setup();

  d->DoseEngineSettings.CollapsibleButton = d->CollapsibleButton_DoseEngineSettings;
  d->DoseEngineSettings.FormLayout = d->formLayout_DoseEngineSettings;
  d->OptimizerSettings.CollapsibleButton = d->CollapsibleButton_OptimizerSettings;
  d->OptimizerSettings.FormLayout = d->formLayout_OptimizerSettings;
  d->LeafSequencerSettings.CollapsibleButton = d->CollapsibleButton_LeafSequencerSettings;
  d->LeafSequencerSettings.FormLayout = d->formLayout_LeafSequencerSettings;

  d->label_SegmentationWarning->setVisible(false);

  // Check for matlab dose calculation module //TODO: Re-enable when matlab dose adaptor is created
  //vtkSlicerExternalBeamPlanningModuleLogic* externalBeamPlanningModuleLogic =
  //  vtkSlicerExternalBeamPlanningModuleLogic::SafeDownCast(this->logic());
  //qSlicerAbstractCoreModule* matlabDoseCalculationModule =
  //  qSlicerCoreApplication::application()->moduleManager()->module("MatlabDoseCalculation");
  //if (matlabDoseCalculationModule)
  //{
  //  vtkSlicerCLIModuleLogic* matlabDoseCalculationModuleLogic =
  //    vtkSlicerCLIModuleLogic::SafeDownCast(matlabDoseCalculationModule->logic());
  //  externalBeamPlanningModuleLogic->SetMatlabDoseCalculationModuleLogic(matlabDoseCalculationModuleLogic);
  //}
  //else
  //{
  //  qWarning() << Q_FUNC_INFO << ": MatlabDoseCalculation module is not found";
  //}

  // Make connections
  connect( d->MRMLNodeComboBox_RtPlan, SIGNAL(currentNodeChanged(vtkMRMLNode*)), this, SLOT(setPlanNode(vtkMRMLNode*)) );

  // Plan parameters section
  connect(d->comboBox_RadiationMode, SIGNAL(currentIndexChanged(int)), this, SLOT(radiationModeChanged(int)));

  connect( d->MRMLNodeComboBox_ReferenceVolume, SIGNAL(currentNodeChanged(vtkMRMLNode*)), this, SLOT(referenceVolumeNodeChanged(vtkMRMLNode*)) );
  connect( d->MRMLNodeComboBox_PlanSegmentation, SIGNAL(currentNodeChanged(vtkMRMLNode*)), this, SLOT(segmentationNodeChanged(vtkMRMLNode*)) );
  connect( d->MRMLNodeComboBox_PlanPOIs, SIGNAL(currentNodeChanged(vtkMRMLNode*)), this, SLOT(poisMarkupsNodeChanged(vtkMRMLNode*)) );

  connect( d->MRMLCoordinatesWidget_IsocenterCoordinates, SIGNAL(coordinatesChanged(double*)), this, SLOT(isocenterCoordinatesChanged(double *)));
  connect( d->pushButton_CenterViewToIsocenter, SIGNAL(clicked()), this, SLOT(centerViewToIsocenterClicked()) );

  connect( d->MRMLSegmentSelectorWidget_TargetStructure, SIGNAL(segmentSelectionChanged(QStringList)), this, SLOT(targetSegmentsChanged(QStringList)) );
  connect( d->checkBox_IsocenterAtTargetCenter, SIGNAL(stateChanged(int)), this, SLOT(isocenterAtTargetCenterCheckboxStateChanged(int)));

  connect(d->MRMLSegmentSelectorWidget_BodyStructure, SIGNAL(currentSegmentChanged(QString)), this, SLOT(bodySegmentChanged(const QString&)));

  // Align the segment comboboxes with the comboboxes above. The selector indents them, and its
  // single and multi selection comboboxes are in different columns, whose spacing remains.
  for (QWidget* selector : { d->MRMLSegmentSelectorWidget_TargetStructure, d->MRMLSegmentSelectorWidget_BodyStructure })
  {
    QFrame* frame = selector->findChild<QFrame*>("frame_Segment");
    if (frame && frame->layout())
    {
      frame->layout()->setContentsMargins(0, 0, 0, 0);
    }
    QFrame* indentedFrame = selector->findChild<QFrame*>("frame_SegmentIndented");
    QGridLayout* grid = indentedFrame ? qobject_cast<QGridLayout*>(indentedFrame->layout()) : nullptr;
    if (grid)
    {
      grid->setHorizontalSpacing(0);
    }
  }

  connect( d->checkBox_InversePlanning, SIGNAL(stateChanged(int)), this, SLOT(inversePlanningCheckboxStateChanged(int)));

  connect( d->comboBox_DoseEngine, SIGNAL(currentTextChanged(const QString&)), this, SLOT(doseEngineChanged(const QString&)) );
  connect( d->doubleSpinBox_RxDose, SIGNAL(valueChanged(double)), this, SLOT(rxDoseChanged(double)) );
  connect( d->spinBox_NumberOfFractions, SIGNAL(valueChanged(int)), this, SLOT(numberOfFractionsChanged(int)) );

  // Output section
  connect( d->MRMLNodeComboBox_DoseVolume, SIGNAL(currentNodeChanged(vtkMRMLNode*)), this, SLOT(doseVolumeNodeChanged(vtkMRMLNode*)) );
  connect( d->MRMLNodeComboBox_DoseROI, SIGNAL(currentNodeChanged(vtkMRMLNode*)), this, SLOT(doseROINodeChanged(vtkMRMLNode*)) );
  connect(d->doubleSpinBox_DoseGridSpacingX, SIGNAL(valueChanged(double)), this, SLOT(doseGridSpacingXComponentChanged(double)));
  connect(d->doubleSpinBox_DoseGridSpacingY, SIGNAL(valueChanged(double)), this, SLOT(doseGridSpacingYComponentChanged(double)));
  connect(d->doubleSpinBox_DoseGridSpacingZ, SIGNAL(valueChanged(double)), this, SLOT(doseGridSpacingZComponentChanged(double)));
  connect(d->pushButton_UseCTGridForDoseGridSpacing, SIGNAL(clicked()), this, SLOT(useCTGridForDoseGridSpacingClicked()));

  // Beams section
  //connect( d->BeamsTableView, SIGNAL(selectionChanged(QItemSelection,QItemSelection)), this, SLOT(beamSelectionChanged(QItemSelection,QItemSelection) ) );
  connect( d->pushButton_AddBeam, SIGNAL(clicked()), this, SLOT(addBeamClicked()) );
  connect( d->pushButton_RemoveBeam, SIGNAL(clicked()), this, SLOT(removeBeamClicked()) );

  // Calculation buttons
  connect( d->pushButton_CalculateDose, SIGNAL(clicked()), this, SLOT(calculateDoseClicked()) );
  connect( d->pushButton_CalculateWED, SIGNAL(clicked()), this, SLOT(calculateWEDClicked()) );
  connect( d->pushButton_ClearDose, SIGNAL(clicked()), this, SLOT(clearDoseClicked()) );

  // Plan Optimization
  connect( d->comboBox_PlanOptimizer, SIGNAL(currentTextChanged(const QString&)), this, SLOT(PlanOptimizerChanged(const QString&)));
  connect( d->pushButton_OptimizePlan, SIGNAL(clicked()), this, SLOT(optimizePlanClicked()));

  // Leaf sequencing
  connect(d->comboBox_LeafSequencer, SIGNAL(currentTextChanged(const QString&)), this, SLOT(leafSequencerChanged(const QString&)));
  connect(d->pushButton_SequencePlan, SIGNAL(clicked()), this, SLOT(sequencePlanClicked()));

  // Objective Table
  connect(d->pushButton_AddObjective, SIGNAL(clicked()), this, SLOT(addObjectiveClicked()));
  connect(d->pushButton_RemoveObjective, SIGNAL(clicked()), this, SLOT(removeObjectiveClicked()));

  // Connect to progress event
  connect( d->DoseEngineLogic, SIGNAL(progressUpdated(double)), this, SLOT(onProgressUpdated(double)) );
  connect( d->PlanOptimizerLogic, SIGNAL(progressInfoUpdated(QString)), this, SLOT(onOptimizerProgressInfoUpdated(QString)) );
  connect( d->PlanOptimizerLogic, SIGNAL(logMessageAdded(QString)), this, SLOT(onOptimizerLogMessageAdded(QString)) );
  connect( d->DoseEngineLogic, SIGNAL(logMessageAdded(QString)), this, SLOT(onDoseEngineLogMessageAdded(QString)) );
  connect( d->LeafSequencerLogic, SIGNAL(progressInfoUpdated(QString)), this, SLOT(onLeafSequencerProgressInfoUpdated(QString)) );
  connect( d->LeafSequencerLogic, SIGNAL(logMessageAdded(QString)), this, SLOT(onOptimizerLogMessageAdded(QString)) );

  // Calculation logs
  d->plainTextEdit_OptimizationLog->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  d->plainTextEdit_DoseCalculationLog->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

  // Hide non-functional items //TODO:
  d->label_DoseROI->setVisible(false);
  d->MRMLNodeComboBox_DoseROI->setVisible(false);

  // Set status text to initial instruction
  d->label_CalculateDoseStatus->setText(tr("Add plan and beam to start planning"));

  // Handle scene change event if occurs
  qvtkConnect( d->logic(), vtkCommand::ModifiedEvent, this, SLOT( onLogicModified() ) );
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateWidgetFromMRML()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());

  // Enable GUI only if a plan node is selected. While a calculation is running, the GUI stays locked.
  if (!d->isCalculationRunning())
  {
    d->CollapsibleButton_PlanParameters->setEnabled(planNode);
    d->CollapsibleButton_Beams->setEnabled(planNode);
    d->CollapsibleButton_DoseCalculation->setEnabled(planNode);
    d->CollapsibleButton_Optimization->setEnabled(planNode && planNode->GetInversePlanFlag());
  }

  if (!planNode)
  {
    // Clear the settings of the previous plan
    this->updateDoseEngineSettings();
    this->updateOptimizerSettings();
    this->updateLeafSequencerSettings();
    return;
  }

  // Plan parameters section
  this->updateRadiationModes();

  // None is enabled for the reference volume and segmentation comboboxes, and invalid selection
  // in plan node is set to GUI so that the user needs to select nodes that are then set to the beams.
  d->MRMLNodeComboBox_ReferenceVolume->setCurrentNode(planNode->GetReferenceVolumeNode());
  d->MRMLNodeComboBox_PlanSegmentation->setCurrentNode(planNode->GetSegmentationNode());

  if (planNode->GetPoisMarkupsFiducialNode() && d->MRMLNodeComboBox_PlanPOIs->currentNode())
  {
    d->MRMLNodeComboBox_PlanPOIs->setCurrentNode(planNode->GetPoisMarkupsFiducialNode());
  }
  if (planNode->GetOutputTotalDoseVolumeNode() && d->MRMLNodeComboBox_DoseVolume->currentNode())
  {
    d->MRMLNodeComboBox_DoseVolume->setCurrentNode(planNode->GetOutputTotalDoseVolumeNode());
  }

  // Set target segments
  d->MRMLSegmentSelectorWidget_TargetStructure->setCurrentNode(planNode->GetSegmentationNode());
  QStringList targetSegmentIDs;
  for (const std::string& id : planNode->GetTargetSegmentIDs())
  {
    targetSegmentIDs << QString::fromStdString(id);
  }
  d->MRMLSegmentSelectorWidget_TargetStructure->setSelectedSegmentIDs(targetSegmentIDs);


  // Set body segment
  d->MRMLSegmentSelectorWidget_BodyStructure->setCurrentNode(planNode->GetSegmentationNode());
  d->MRMLSegmentSelectorWidget_BodyStructure->setCurrentSegmentID(planNode->GetBodySegmentID());

  // Update isocenter specification
  d->checkBox_IsocenterAtTargetCenter->setChecked(planNode->GetIsocenterSpecification() == vtkMRMLRTPlanNode::CenterOfTarget);
  // Update isocenter controls based on plan isocenter position
  this->updateIsocenterPosition();

  // Update Dose Grid Spacing
  d->doubleSpinBox_DoseGridSpacingX->setValue(planNode->GetDoseGridSpacing()[0]);
  d->doubleSpinBox_DoseGridSpacingY->setValue(planNode->GetDoseGridSpacing()[1]);
  d->doubleSpinBox_DoseGridSpacingZ->setValue(planNode->GetDoseGridSpacing()[2]);

  // Populate dose engines combobox and make selection
  this->updateDoseEngines();

  // Populate optimiization engines combobox
  this->updatePlanOptimizers();

  // Populate leaf sequencers combobox
  this->updateLeafSequencers();

  // Set prescription
  d->doubleSpinBox_RxDose->setValue(planNode->GetRxDose());
  d->spinBox_NumberOfFractions->setValue(planNode->GetNumberOfFractions());

  this->updateDoseEngineDependentWidgets();
  this->updateDoseEngineSettings();
  this->updateCalculationButtonsState();
  this->updateSegmentationWarning();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateCalculationButtonsState()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  // While a calculation is running, the buttons are used for cancelling
  if (d->isCalculationRunning())
  {
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  bool hasBeams = planNode && planNode->GetNumberOfBeams() > 0;
  QString disabledReason = hasBeams ? QString() : tr("The plan contains no beams. Add a beam first.");

  // The optimization section is disabled without inverse planning, so explain why with a tooltip.
  // Clear it otherwise, as Qt shows it on all widgets in the section that have no own tooltip.
  bool inversePlanning = planNode && planNode->GetInversePlanFlag();
  d->CollapsibleButton_Optimization->setToolTip(inversePlanning ? QString()
    : tr("Optimization requires 'Inverse Treatment Planning' to be enabled in the plan parameters"));

  d->pushButton_CalculateDose->setEnabled(hasBeams);
  d->pushButton_CalculateDose->setToolTip(disabledReason);
  d->pushButton_OptimizePlan->setEnabled(hasBeams && planNode->GetInversePlanFlag());
  d->pushButton_OptimizePlan->setToolTip(disabledReason);

  // Sequencing needs the optimized fluence of the beams and the requirements of the sequencer
  qSlicerAbstractLeafSequencer* sequencer = (planNode && planNode->GetLeafSequencerName())
    ? qSlicerLeafSequencerPluginHandler::instance()->leafSequencerByName(planNode->GetLeafSequencerName()) : nullptr;
  QString sequencingDisabledReason = !sequencer ? tr("No leaf sequencer available")
    : sequencer->sequencingUnavailableReason(planNode);
  d->pushButton_SequencePlan->setEnabled(inversePlanning && sequencingDisabledReason.isEmpty());
  d->pushButton_SequencePlan->setToolTip(sequencingDisabledReason.isEmpty()
    ? tr("Sequence the optimized fluence of the beams into MLC segments") : sequencingDisabledReason);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateSegmentationWarning()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  QString warning;
  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  vtkMRMLScalarVolumeNode* referenceVolumeNode = planNode ? planNode->GetReferenceVolumeNode() : nullptr;
  vtkMRMLSegmentationNode* segmentationNode = planNode ? planNode->GetSegmentationNode() : nullptr;
  if (referenceVolumeNode && segmentationNode)
  {
    QString segmentationName = QString::fromUtf8(segmentationNode->GetName());
    QString volumeName = QString::fromUtf8(referenceVolumeNode->GetName());

    // Segments outside the reference volume give empty structures in the dose calculation
    double volumeBounds[6] = { 0.0 };
    double segmentationBounds[6] = { 0.0 };
    referenceVolumeNode->GetRASBounds(volumeBounds);
    segmentationNode->GetRASBounds(segmentationBounds);
    bool segmentationEmpty = segmentationBounds[0] > segmentationBounds[1];
    bool overlap = true;
    for (int axis = 0; axis < 3; ++axis)
    {
      if (segmentationBounds[2 * axis] > volumeBounds[2 * axis + 1] || segmentationBounds[2 * axis + 1] < volumeBounds[2 * axis])
      {
        overlap = false;
      }
    }

    // Study of the volume and the segmentation (only available for data in a DICOM study)
    vtkIdType volumeStudyItemID = 0;
    vtkIdType segmentationStudyItemID = 0;
    vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->mrmlScene());
    if (shNode)
    {
      std::string studyLevel = vtkMRMLSubjectHierarchyConstants::GetDICOMLevelStudy();
      volumeStudyItemID = shNode->GetItemAncestorAtLevel(shNode->GetItemByDataNode(referenceVolumeNode), studyLevel);
      segmentationStudyItemID = shNode->GetItemAncestorAtLevel(shNode->GetItemByDataNode(segmentationNode), studyLevel);
    }

    // Volume the segmentation was created on (not set for all segmentations)
    vtkMRMLNode* segmentationReferenceNode = segmentationNode->GetNodeReference(
      vtkMRMLSegmentationNode::GetReferenceImageGeometryReferenceRole().c_str());

    if (!segmentationEmpty && !overlap)
    {
      warning = tr("Structure set '%1' lies outside the reference volume '%2'.").arg(segmentationName).arg(volumeName);
    }
    else if (volumeStudyItemID && segmentationStudyItemID && volumeStudyItemID != segmentationStudyItemID)
    {
      warning = tr("Structure set '%1' belongs to a different study than the reference volume '%2'.")
        .arg(segmentationName).arg(volumeName);
    }
    else if (segmentationReferenceNode && segmentationReferenceNode != referenceVolumeNode)
    {
      warning = tr("Structure set '%1' was created on '%2', not on the reference volume '%3'. Make sure it is registered to it.")
        .arg(segmentationName).arg(QString::fromUtf8(segmentationReferenceNode->GetName())).arg(volumeName);
    }
  }

  d->label_SegmentationWarning->setText(warning.isEmpty() ? QString() : tr("Warning: %1").arg(warning));
  d->label_SegmentationWarning->setVisible(!warning.isEmpty());
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::lockWidgetsWhileRunning(QWidget* runningSection, const QList<QWidget*>& keptWidgets)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  // The calculation processes events to show its progress, so the user could change the plan
  // during it. Disable everything except the running section's cancel button, status and log.
  auto disableWidget = [d, &keptWidgets](QWidget* widget)
  {
    // Widgets that were disabled before stay untouched, so they are not enabled after the run
    if (keptWidgets.contains(widget) || !widget->isEnabled())
    {
      return;
    }
    widget->setEnabled(false);
    d->WidgetsDisabledWhileRunning << widget;
  };
  for (QWidget* widget : this->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
  {
    if (widget != runningSection)
    {
      disableWidget(widget);
      continue;
    }
    // The running section contains the kept widgets, so disable its widgets individually
    for (QWidget* sectionWidget : runningSection->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
    {
      disableWidget(sectionWidget);
    }
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::unlockWidgetsAfterRunning()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  for (QPointer<QWidget>& widget : d->WidgetsDisabledWhileRunning)
  {
    if (widget)
    {
      widget->setEnabled(true);
    }
  }
  d->WidgetsDisabledWhileRunning.clear();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::setPlanNode(vtkMRMLNode* node)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->mrmlScene());
  if (!shNode)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access subject hierarchy node";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(node);

  // Make sure the plan node is selected (in case the function was not called by the selector combobox signal)
  d->MRMLNodeComboBox_RtPlan->setCurrentNode(planNode);

  // Set plan node in beams table
  d->BeamsTableView->setPlanNode(planNode);

  // Set plan node in objectives table
  d->ObjectivesTableWidget->setPlanNode(planNode);

  // Each time the node is modified, the qt widgets are updated
  qvtkReconnect(planNode, vtkCommand::ModifiedEvent, this, SLOT(updateWidgetFromMRML()));
  qvtkReconnect(planNode, vtkMRMLRTPlanNode::IsocenterModifiedEvent, this, SLOT(updateIsocenterPosition()));
  qvtkReconnect(planNode, vtkMRMLRTPlanNode::BeamAdded, this, SLOT(updateCalculationButtonsState()));
  qvtkReconnect(planNode, vtkMRMLRTPlanNode::BeamRemoved, this, SLOT(updateCalculationButtonsState()));

  if (planNode)
  {
    // Set inverse flag according to plan
    d->checkBox_InversePlanning->setChecked(planNode->GetInversePlanFlag());

    // Set input segmentation and reference volume if specified by DICOM
    vtkIdType planShItemID = shNode->GetItemByDataNode(planNode);
    if (!planShItemID)
    {
      qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy item for plan " << planNode->GetName();
      return;
    }
    vtkIdType referencedSegmentationShItemID = vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID;
    std::vector<vtkIdType> referencedShItemsFromPlan = shNode->GetItemsReferencedFromItemByDICOM(planShItemID);
    for (std::vector<vtkIdType>::iterator refIt=referencedShItemsFromPlan.begin(); refIt!=referencedShItemsFromPlan.end(); ++refIt)
    {
      vtkIdType referencedShItemID = (*refIt);
      vtkMRMLSegmentationNode* referencedSegmentationNode = vtkMRMLSegmentationNode::SafeDownCast(
        shNode->GetItemDataNode(referencedShItemID) );
      if (referencedSegmentationNode)
      {
        // Referenced structure set segmentation node found
        referencedSegmentationShItemID = referencedShItemID;
        planNode->SetAndObserveSegmentationNode(referencedSegmentationNode);
        break;
      }
    }

    // Look for the reference anatomical volume too if referenced structure set was found
    if (referencedSegmentationShItemID)
    {
      std::vector<vtkIdType> referencedShItemsFromStructureSet = shNode->GetItemsReferencedFromItemByDICOM(referencedSegmentationShItemID);
      for (std::vector<vtkIdType>::iterator refIt=referencedShItemsFromStructureSet.begin(); refIt!=referencedShItemsFromStructureSet.end(); ++refIt)
      {
        vtkIdType referencedShItemID = (*refIt);
        vtkMRMLScalarVolumeNode* referencedVolumeNode = vtkMRMLScalarVolumeNode::SafeDownCast(
          shNode->GetItemDataNode(referencedShItemID) );
        if (referencedVolumeNode)
        {
          // Referenced volume found, set it as referenced anatomical volume
          planNode->SetAndObserveReferenceVolumeNode(referencedVolumeNode);
          break;
        }
      }
    }

    // Set dose engine from UI if not specified in plan
    if (!planNode->GetDoseEngineName())
    {
      planNode->SetDoseEngineName(d->comboBox_DoseEngine->currentText().toUtf8().constData());
    }


    // Set optimizer if not specified in plan
    if (!planNode->GetPlanOptimizerName() )
    {
      planNode->SetPlanOptimizerName(d->comboBox_PlanOptimizer->currentText().toUtf8().constData());
    }


    // Trigger update of IEC logic based on the first beam
    if (planNode->GetNumberOfBeams() > 0)
    {
      vtkMRMLRTBeamNode* firstBeamNode = planNode->GetBeamByNumber(1);
      if (firstBeamNode)
      {
        firstBeamNode->InvokeCustomModifiedEvent(vtkMRMLRTBeamNode::BeamTransformModified);
      }
    }

    // Clear instructions text
    d->label_CalculateDoseStatus->setText("");
    d->label_OptimizationStatus->setText("");
  }

  this->updateWidgetFromMRML();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::onLogicModified()
{
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::referenceVolumeNodeChanged(vtkMRMLNode* node)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    if (node)
    {
      qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    }
    return;
  }

  planNode->DisableModifiedEventOn();
  planNode->SetAndObserveReferenceVolumeNode(vtkMRMLScalarVolumeNode::SafeDownCast(node));
  planNode->DisableModifiedEventOff();

  this->updateSegmentationWarning();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::segmentationNodeChanged(vtkMRMLNode* node)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    if (node)
    {
      qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    }
    return;
  }

  vtkMRMLSegmentationNode* segmentationNode = vtkMRMLSegmentationNode::SafeDownCast(node);
  bool segmentationChanged = (planNode->GetSegmentationNode() != segmentationNode);

  planNode->DisableModifiedEventOn();
  planNode->SetAndObserveSegmentationNode(segmentationNode);
  planNode->DisableModifiedEventOff();

  // Set segmentation node to target and body selector
  d->MRMLSegmentSelectorWidget_TargetStructure->setCurrentNode(node);
  d->MRMLSegmentSelectorWidget_BodyStructure->setCurrentNode(node);

  // Segment IDs belong to the previous segmentation, and the body selector would otherwise
  // select the first segment of the new one, so reset target and body to none
  if (segmentationChanged)
  {
    d->MRMLSegmentSelectorWidget_TargetStructure->setSelectedSegmentIDs(QStringList());
    d->MRMLSegmentSelectorWidget_BodyStructure->setCurrentSegmentID(QString());

    planNode->DisableModifiedEventOn();
    planNode->SetTargetSegmentIDs(std::vector<std::string>());
    planNode->SetBodySegmentID("");
    planNode->DisableModifiedEventOff();
  }

  this->updateSegmentationWarning();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::poisMarkupsNodeChanged(vtkMRMLNode* node)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    if (node)
    {
      qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    }
    return;
  }

  planNode->DisableModifiedEventOn();
  planNode->SetAndObservePoisMarkupsFiducialNode(vtkMRMLMarkupsFiducialNode::SafeDownCast(node));
  planNode->DisableModifiedEventOff();

  if (!node)
  {
    // Do not update beams or isocenter if no markups node was given
    return;
  }

  // Update beam transforms based on new isocenter
  std::vector<vtkMRMLRTBeamNode*> beams;
  planNode->GetBeams(beams);
  for (std::vector<vtkMRMLRTBeamNode*>::iterator beamIt = beams.begin(); beamIt != beams.end(); ++beamIt)
  {
    // Calculate transform from beam parameters and isocenter from plan
    vtkMRMLRTBeamNode* beamNode = (*beamIt);
    beamNode->InvokeCustomModifiedEvent(vtkMRMLRTBeamNode::BeamTransformModified);
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::rxDoseChanged(double value)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  planNode->DisableModifiedEventOn();
  planNode->SetRxDose(value);
  planNode->DisableModifiedEventOff();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::numberOfFractionsChanged(int value)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  planNode->DisableModifiedEventOn();
  planNode->SetNumberOfFractions(value);
  planNode->DisableModifiedEventOff();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::doseVolumeNodeChanged(vtkMRMLNode* node)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    if (node)
    {
      qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    }
    return;
  }

  planNode->DisableModifiedEventOn();
  planNode->SetAndObserveOutputTotalDoseVolumeNode(vtkMRMLScalarVolumeNode::SafeDownCast(node));
  planNode->DisableModifiedEventOff();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::doseROINodeChanged(vtkMRMLNode* node)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    if (node)
    {
      qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    }
    return;
  }

  qWarning() << Q_FUNC_INFO << ": Not implemented";

  //TODO:
  // planNode->DisableModifiedEventOn();
  // planNode->SetAndObserveDoseROINode(vtkMRMLMarkupsROINode::SafeDownCast(node));
  // planNode->DisableModifiedEventOff();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::doseGridSpacingComponentChanged(int index, double value)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  planNode->DisableModifiedEventOn();
  planNode->SetDoseGridSpacingComponent(index, value);
  planNode->DisableModifiedEventOff();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::doseGridSpacingXComponentChanged(double value)
{
  this->doseGridSpacingComponentChanged(0, value);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::doseGridSpacingYComponentChanged(double value)
{
  this->doseGridSpacingComponentChanged(1, value);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::doseGridSpacingZComponentChanged(double value)
{
  this->doseGridSpacingComponentChanged(2, value);
}

//----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::useCTGridForDoseGridSpacingClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }


  planNode->DisableModifiedEventOn();
  planNode->SetDoseGridSpacingToCTGridSpacing();
  planNode->DisableModifiedEventOff();

  // Update GUI
  this->updateWidgetFromMRML();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::targetSegmentsChanged(QStringList targetSegmentIDs)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  // Set target segment ID
  planNode->DisableModifiedEventOn();
  std::vector<std::string> ids;
  for (const QString& id : targetSegmentIDs)
  {
    ids.push_back(id.toStdString());
  }
  planNode->SetTargetSegmentIDs(ids);
  planNode->DisableModifiedEventOff();

  // Without a target the isocenter keeps its position until a new target is selected
  if (planNode->GetIsocenterSpecification() == vtkMRMLRTPlanNode::CenterOfTarget && !targetSegmentIDs.isEmpty())
  {
    planNode->SetIsocenterToTargetCenter();
    this->centerViewToIsocenterClicked();
  }

  // Trigger update of IEC logic based on the first beam
  if (planNode->GetNumberOfBeams() > 0)
  {
    vtkMRMLRTBeamNode* firstBeamNode = planNode->GetBeamByNumber(1);
    if (firstBeamNode)
    {
      firstBeamNode->InvokeCustomModifiedEvent(vtkMRMLRTBeamNode::BeamTransformModified);
    }
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::bodySegmentChanged(const QString& segment)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  // Set body segment ID
  planNode->DisableModifiedEventOn();
  planNode->SetBodySegmentID(segment.toUtf8().constData());
  planNode->DisableModifiedEventOff();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::isocenterAtTargetCenterCheckboxStateChanged(int state)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  if (state > 0)
  {
    planNode->SetIsocenterSpecification(vtkMRMLRTPlanNode::CenterOfTarget);
  }
  else
  {
    planNode->SetIsocenterSpecification(vtkMRMLRTPlanNode::ArbitraryPoint);
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::isocenterCoordinatesChanged(double* coords)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  // If isocenter specification is CenterOfTarget, then reset it to previous isocenter
  if (planNode->GetIsocenterSpecification() == vtkMRMLRTPlanNode::CenterOfTarget)
  {
    this->updateIsocenterPosition();
  }
  else // Otherwise (if ArbitraryPoint) set coordinates as isocenter position
  {
    planNode->DisableModifiedEventOn();
    planNode->SetIsocenterPosition(coords);
    planNode->DisableModifiedEventOff();
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::centerViewToIsocenterClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  // Get isocenter position
  double isocenter[3] = {0.0,0.0,0.0};
  if (!planNode->GetIsocenterPosition(isocenter))
  {
    qCritical() << Q_FUNC_INFO << ": Failed to get plan isocenter for plan " << planNode->GetName();
  }

  // Navigate slice views to position
  std::vector<vtkMRMLNode*> nodes;
  this->mrmlScene()->GetNodesByClass("vtkMRMLSliceNode", nodes);
  for (std::vector<vtkMRMLNode*>::iterator nodeIt=nodes.begin(); nodeIt!=nodes.end(); ++nodeIt)
  {
    vtkMRMLSliceNode* sliceNode = vtkMRMLSliceNode::SafeDownCast(*nodeIt);
    sliceNode->JumpSlice(isocenter[0], isocenter[1], isocenter[2]);
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateIsocenterPosition()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  // Get isocenter position
  double isocenter[3] = {0.0,0.0,0.0};
  if (!planNode->GetIsocenterPosition(isocenter))
  {
    qCritical() << Q_FUNC_INFO << ": Failed to get plan isocenter for plan " << planNode->GetName();
  }

  d->MRMLCoordinatesWidget_IsocenterCoordinates->blockSignals(true);
  d->MRMLCoordinatesWidget_IsocenterCoordinates->setCoordinates(isocenter);
  d->MRMLCoordinatesWidget_IsocenterCoordinates->blockSignals(false);
}

//------------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::radiationModeChanged(int index)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  std::string radiationMode = d->comboBox_RadiationMode->itemData(index).toString().toStdString();
  if (radiationMode.empty() || radiationMode == planNode->GetRadiationMode())
  {
    return;
  }

  // Ion beams and conventional beams are different node types, so switching between ion and
  // non-ion modes removes the beams. Switching e.g. from protons to carbon keeps them.
  // A mode that is not known as ion or non-ion keeps the beam type
  bool ionPlan = vtkMRMLRTPlanNode::IsIonRadiationMode(radiationMode);
  if (ionPlan != planNode->GetIonPlanFlag())
  {
    // Deleting every beam in the plan is not something the user can undo, so ask for confirmation
    if (planNode->GetNumberOfBeams() > 0)
    {
      QString message = tr("Ion beams and conventional beams are different types of objects that cannot be "
        "converted into one another, so changing between an ion and a non-ion radiation mode deletes every "
        "beam currently in plan '%1'.\n\nDo you want to continue?").arg(planNode->GetName());
      QMessageBox::StandardButton answer = QMessageBox::question(
        this, tr("Delete all beams in the plan?"), message,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
      if (answer != QMessageBox::Yes)
      {
        const QSignalBlocker blocker(d->comboBox_RadiationMode);
        d->comboBox_RadiationMode->setCurrentIndex(
          d->comboBox_RadiationMode->findData(QString::fromStdString(planNode->GetRadiationMode())));
        return;
      }
    }
    planNode->RemoveAllBeams();

    // Update beam parameters for ion plan
    qSlicerDoseEnginePluginHandler::DoseEngineListType engines =
      qSlicerDoseEnginePluginHandler::instance()->registeredDoseEngines();
    for (qSlicerAbstractDoseEngine* engine : engines)
    {
      if (engine->canDoIonPlan())
      {
        engine->updateBeamParametersForIonPlan(ionPlan);
      }
    }
  }

  // Also sets the ion plan flag. The plan modification updates the dose engine list.
  //TODO: Throws error if any beam in the plan is not fully initialized (e.g., missing ScanSpotTableNode).
  //      Setting the ion plan flag (here through SetRadiationMode) triggers beam visualization (CreateBeamPolyData),
  //      which fails if setup is incomplete. Ensure all beams are fully configured before setting this flag to true.
  planNode->SetRadiationMode(radiationMode);
}

//------------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateRadiationModes()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    return;
  }

  // Modes of all registered dose engines and the plan's mode
  QString planMode = QString::fromStdString(planNode->GetRadiationMode());
  QStringList availableModes;
  for (qSlicerAbstractDoseEngine* engine : qSlicerDoseEnginePluginHandler::instance()->registeredDoseEngines())
  {
    availableModes << engine->supportedRadiationModes();
  }
  availableModes << planMode;
  availableModes.removeDuplicates();
  // Photons and protons first, then other ion modes, then other non-ion modes.
  // Within a group the engines' order is kept. Unknown modes are skipped.
  static QStringList warnedUnknownModes;
  QStringList nonIonModes, ionModes;
  for (const QString& mode : availableModes)
  {
    if (vtkMRMLRTPlanNode::IsNonIonRadiationMode(mode.toStdString()))
    {
      nonIonModes << mode;
    }
    else if (vtkMRMLRTPlanNode::IsIonRadiationMode(mode.toStdString()))
    {
      ionModes << mode;
    }
    else if (!warnedUnknownModes.contains(mode))
    {
      qWarning() << Q_FUNC_INFO << ": Unknown radiation mode" << mode << "of a dose engine is not offered";
      warnedUnknownModes << mode;
    }
  }
  QStringList modes = ionModes + nonIonModes;
  for (const QString& commonMode : { QString("protons"), QString("photons") })
  {
    if (modes.removeOne(commonMode))
    {
      modes.prepend(commonMode);
    }
  }

  const QSignalBlocker blocker(d->comboBox_RadiationMode);
  QStringList currentModes;
  for (int i = 0; i < d->comboBox_RadiationMode->count(); ++i)
  {
    currentModes << d->comboBox_RadiationMode->itemData(i).toString();
  }
  if (currentModes.join(",") != modes.join(","))
  {
    d->comboBox_RadiationMode->clear();
    for (const QString& mode : modes)
    {
      d->comboBox_RadiationMode->addItem(
        QString::fromStdString(vtkMRMLRTPlanNode::GetRadiationModeDisplayName(mode.toStdString())), mode);
    }
  }
  d->comboBox_RadiationMode->setCurrentIndex(d->comboBox_RadiationMode->findData(planMode));
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::inversePlanningCheckboxStateChanged(int state)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  planNode->SetInversePlanFlag(state);
  this->updateCalculationButtonsState();
  d->CollapsibleButton_Optimization->setEnabled(state);

  // Update dose engines
  this->updateDoseEngines();

  // Update Optimization engines
  this->updatePlanOptimizers();
  this->updateLeafSequencers();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateDoseEngines()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  QString radiationMode = QString::fromStdString(planNode->GetRadiationMode());

  //Check if Inverse Planning is selected
  bool inversePlanning = d->checkBox_InversePlanning->isChecked();

  // Always refill and select the plan's engine, as the plan may have changed even if the list did not
  qSlicerDoseEnginePluginHandler::DoseEngineListType engines =
    qSlicerDoseEnginePluginHandler::instance()->registeredDoseEngines();

  d->comboBox_DoseEngine->blockSignals(true);
  d->comboBox_DoseEngine->clear();

  for (qSlicerDoseEnginePluginHandler::DoseEngineListType::iterator engineIt = engines.begin();
    engineIt != engines.end(); ++engineIt)
  {
    // Skip engines that don't support the plan's radiation mode or inverse planning if active
    if (!(*engineIt)->supportedRadiationModes().contains(radiationMode) || (inversePlanning && !(*engineIt)->isInverse()))
    {
        continue;
    }
    d->comboBox_DoseEngine->addItem((*engineIt)->name());
  }

  //TODO: Refine sanity handling of the case when no engines are available?
  if (d->comboBox_DoseEngine->count() == 0)
  {
      //qCritical() << Q_FUNC_INFO << ": No dose engines available";
      d->comboBox_DoseEngine->addItem(tr("No dose engines available"));
      d->comboBox_DoseEngine->setCurrentIndex(0);
      d->comboBox_DoseEngine->setDisabled(true);
      return;
  }
  else
      d->comboBox_DoseEngine->setDisabled(false);

  // Select previously selected engine
  QString selectedEngineName(planNode->GetDoseEngineName() ? planNode->GetDoseEngineName() : "");
  int index = d->comboBox_DoseEngine->findText(selectedEngineName);
  if (index != -1)
  {
    d->comboBox_DoseEngine->setCurrentIndex(index);
  }
  // If previous selection not found (e.g. no selection has been made yet), then select first engine
  else
  {
    d->comboBox_DoseEngine->setCurrentIndex(0);
  }
  // Apply engine selection (signals are blocked, plus if first index has been selected and it has
  // not been applied, then it needs to be done now)
  this->doseEngineChanged(d->comboBox_DoseEngine->currentText());

  // Update beam parameter tab visibility
  d->DoseEngineLogic->applyDoseEngineInPlan(planNode);

  d->updatePyRadPlanComboBoxItems();
  d->comboBox_DoseEngine->blockSignals(false);
}

void qSlicerExternalBeamPlanningModuleWidget::updatePlanOptimizers()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  // Always refill and select the plan's optimizer, as the plan may have changed even if the list did not
  qSlicerPlanOptimizerPluginHandler::PlanOptimizerListType engines =
    qSlicerPlanOptimizerPluginHandler::instance()->registeredPlanOptimizers();

  d->comboBox_PlanOptimizer->blockSignals(true);
  d->comboBox_PlanOptimizer->clear();

  for (qSlicerPlanOptimizerPluginHandler::PlanOptimizerListType::iterator engineIt = engines.begin();
    engineIt != engines.end(); ++engineIt)
  {
    d->comboBox_PlanOptimizer->addItem((*engineIt)->name());
  }

  //TODO: Refine sanity handling of the case when no engines are available?
  if (d->comboBox_PlanOptimizer->count() == 0)
  {
    //qCritical() << Q_FUNC_INFO << ": No dose engines available";
    d->comboBox_PlanOptimizer->addItem(tr("No optimizers available"));
    d->comboBox_PlanOptimizer->setCurrentIndex(0);
    d->comboBox_PlanOptimizer->setDisabled(true);
    return;
  }
  else
    d->comboBox_PlanOptimizer->setDisabled(false);

  // Select previously selected engine
  QString selectedEngineName(planNode->GetPlanOptimizerName() ? planNode->GetPlanOptimizerName() : "");
  int index = d->comboBox_PlanOptimizer->findText(selectedEngineName);
  if (index != -1)
  {
    d->comboBox_PlanOptimizer->setCurrentIndex(index);
  }
  // If previous selection not found (e.g. no selection has been made yet), then select first engine
  else
  {
    d->comboBox_PlanOptimizer->setCurrentIndex(0);
  }
  // Apply engine selection (signals are blocked, plus if first index has been selected and it has
  // not been applied, then it needs to be done now)
  this->PlanOptimizerChanged(d->comboBox_PlanOptimizer->currentText());
  this->updateOptimizerSettings();

  d->updatePyRadPlanComboBoxItems();
  d->comboBox_PlanOptimizer->blockSignals(false);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::doseEngineChanged(const QString &text)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  if (planNode->GetDoseEngineName() && !text.compare(planNode->GetDoseEngineName()))
  {
    return;
  }

  // Get newly selected dose engine
  qSlicerAbstractDoseEngine* selectedEngine =
    qSlicerDoseEnginePluginHandler::instance()->doseEngineByName(text.toUtf8().constData());
  if (!selectedEngine)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access dose engine with name" << text;
    return;
  }

  qDebug() << "Dose engine selection changed to " << text;
  planNode->DisableModifiedEventOn();
  planNode->SetDoseEngineName(selectedEngine->name().toUtf8().constData());
  planNode->DisableModifiedEventOff();

  this->updateDoseEngineDependentWidgets();
  this->updateDoseEngineSettings();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateDoseEngineDependentWidgets()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  qSlicerAbstractDoseEngine* engine = (planNode && planNode->GetDoseEngineName())
    ? qSlicerDoseEnginePluginHandler::instance()->doseEngineByName(planNode->GetDoseEngineName()) : nullptr;
  if (!engine)
  {
    return;
  }

  d->MRMLSegmentSelectorWidget_BodyStructure->setEnabled(engine->supportsBodySegment());

  bool usesFractions = engine->usesNumberOfFractions();
  d->label_NumberOfFractions->setEnabled(usesFractions);
  d->spinBox_NumberOfFractions->setEnabled(usesFractions);
  d->spinBox_NumberOfFractions->setToolTip(usesFractions ? tr("Number of fractions of the plan")
    : tr("'%1' does not use the number of fractions").arg(engine->name()));
}

//-----------------------------------------------------------------------------
vtkMRMLRTBeamNode* qSlicerExternalBeamPlanningModuleWidget::currentBeamNode()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return nullptr;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return nullptr;
  }

  QStringList beamNodeIDs = d->BeamsTableView->selectedBeamNodeIDs();
  if (beamNodeIDs.isEmpty())
  {
    return nullptr;
  }
  else if (beamNodeIDs.count() > 1)
  {
    qWarning() << Q_FUNC_INFO << ": Multiple beams selected, the first one is used for the current operation";
  }

  return vtkMRMLRTBeamNode::SafeDownCast( this->mrmlScene()->GetNodeByID(beamNodeIDs[0].toUtf8().constData()) );
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::addBeamClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  // Create new beam node by replicating currently selected beam
  vtkMRMLRTBeamNode* beamNode = d->DoseEngineLogic->createBeamInPlan(planNode);
  if (!beamNode)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to add beam";
    return;
  }

  // Add engine-specific beam parameters to newly created beam node
  qSlicerAbstractDoseEngine* selectedEngine =
    qSlicerDoseEnginePluginHandler::instance()->doseEngineByName(planNode->GetDoseEngineName());
  if (!selectedEngine)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access dose engine with name" << planNode->GetDoseEngineName();
    return;
  }
  selectedEngine->addBeamParameterAttributesToBeamNode(beamNode);

  // Clear instruction text
  d->label_CalculateDoseStatus->setText("");
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::removeBeamClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  QStringList beamNodeIDs = d->BeamsTableView->selectedBeamNodeIDs();
  foreach (QString beamNodeID, beamNodeIDs)
  {
    // Remove beam
    vtkMRMLRTBeamNode* beamNode = vtkMRMLRTBeamNode::SafeDownCast(
      this->mrmlScene()->GetNodeByID(beamNodeID.toUtf8().constData()) );
    planNode->RemoveBeam(beamNode);
  }
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::calculateDoseClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  // While the calculation is running, the button cancels it
  if (d->RunningDoseEngine)
  {
    d->RunningDoseEngine->requestCancel();
    d->pushButton_CalculateDose->setEnabled(false);
    d->label_CalculateDoseStatus->setText(tr("Cancelling..."));
    d->plainTextEdit_DoseCalculationLog->appendPlainText(tr("Cancelling..."));
    return;
  }

  d->label_CalculateDoseStatus->setText(tr("Starting dose calculation..."));

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->mrmlScene());
  if (!shNode)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access subject hierarchy node";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    QString errorString(tr("No RT plan node selected"));
    d->label_CalculateDoseStatus->setText(errorString);
    qCritical() << Q_FUNC_INFO << ": " << errorString;
    return;
  }

  // Get selected dose engine
  qSlicerAbstractDoseEngine* selectedEngine =
    qSlicerDoseEnginePluginHandler::instance()->doseEngineByName(planNode->GetDoseEngineName());
  if (!selectedEngine)
  {
    QString errorString = tr("Unable to access dose engine with name %1").arg(planNode->GetDoseEngineName() ? planNode->GetDoseEngineName() : "nullptr");
    d->label_CalculateDoseStatus->setText(errorString);
    qCritical() << Q_FUNC_INFO << ": " << errorString;
    return;
  }

  // If inverse planning is selected, we do a sanity check for the dose engine capabilities
  if (d->checkBox_InversePlanning->isChecked() && !selectedEngine->isInverse())
  {
    QString errorString = tr("Selected Dose Engine %1 can't do dose influence matrix calculation!").arg(planNode->GetDoseEngineName() ? planNode->GetDoseEngineName() : "nullptr");
    d->label_CalculateDoseStatus->setText(errorString);
    qCritical() << Q_FUNC_INFO << ": " << errorString;
    return;
  }

  // Create and select output dose volume if missing
  vtkSmartPointer<vtkMRMLScalarVolumeNode> newDoseVolume;
  if (!d->checkBox_InversePlanning->isChecked() && !planNode->GetOutputTotalDoseVolumeNode())
  {
    vtkIdType planShItemID = shNode->GetItemByDataNode(planNode);
    if (!planShItemID)
    {
      qCritical() << Q_FUNC_INFO << ": Invalid subject hierarchy item for plan " << planNode->GetName();
      return;
    }
    newDoseVolume = vtkSmartPointer<vtkMRMLScalarVolumeNode>::New();
    std::string newDoseVolumeName = std::string(planNode->GetName()) + selectedEngine->totalDoseVolumeNameSuffix().toStdString();
    newDoseVolume->SetName(newDoseVolumeName.c_str());
    this->mrmlScene()->AddNode(newDoseVolume);

    // Move total dose volume under study (same branch as plan)
    shNode->SetItemParent(shNode->GetItemByDataNode(newDoseVolume), shNode->GetItemParent(planShItemID));

    // Set volume to plan
    planNode->SetAndObserveOutputTotalDoseVolumeNode(newDoseVolume);

    // Set also on UI
    bool wasBlocked = d->MRMLNodeComboBox_DoseVolume->blockSignals(true);
    d->MRMLNodeComboBox_DoseVolume->setCurrentNode(newDoseVolume);
    d->MRMLNodeComboBox_DoseVolume->blockSignals(wasBlocked);
  }

  // Start timer
  QElapsedTimer time;
  time.start();
  // Set busy cursor
  QApplication::setOverrideCursor(QCursor(Qt::BusyCursor));

  // Start a fresh log for this run
  d->plainTextEdit_DoseCalculationLog->clear();
  d->CollapsibleButton_DoseCalculationLog->setCollapsed(false);

  // Turn the button into a cancel button. Without engine support the calculation can only stop between beams.
  d->RunningDoseEngine = selectedEngine;
  this->lockWidgetsWhileRunning(d->CollapsibleButton_DoseCalculation,
    { d->pushButton_CalculateDose, d->label_CalculateDoseStatus, d->CollapsibleButton_DoseCalculationLog });
  QString calculateButtonText = d->pushButton_CalculateDose->text();
  d->pushButton_CalculateDose->setText(tr("Cancel"));
  d->pushButton_CalculateDose->setEnabled(true);
  // Slicer does not respond while such an engine calculates a beam, so the tooltip can't be shown then.
  // The note is therefore also written to the log.
  QString cancelNote;
  if (selectedEngine->canCancel())
  {
    d->pushButton_CalculateDose->setToolTip(tr("Cancel the calculation"));
  }
  else
  {
    cancelNote = tr("'%1' can't stop within a beam. Cancelling stops the calculation after the current beam.").arg(selectedEngine->name());
    d->pushButton_CalculateDose->setToolTip(cancelNote);
  }

  // Calculate dose
  QString errorMessage;
  if (d->checkBox_InversePlanning->isChecked())
  {
    QString message = tr("Starting dose influence matrix calculation...");
    qDebug() << Q_FUNC_INFO << ": " << message;
    d->plainTextEdit_DoseCalculationLog->appendPlainText(tr("Starting dose influence matrix calculation of plan '%1' using %2")
      .arg(QString::fromUtf8(planNode->GetName())).arg(selectedEngine->name()));
    if (!cancelNote.isEmpty())
    {
      d->plainTextEdit_DoseCalculationLog->appendPlainText(tr("Note: %1").arg(cancelNote));
    }
    errorMessage = d->DoseEngineLogic->calculateDoseInfluenceMatrix(planNode);
  }
  else
  {
    QString message = tr("Starting forward dose calculation...");
    qDebug() << Q_FUNC_INFO << ": " << message;
    d->plainTextEdit_DoseCalculationLog->appendPlainText(tr("Starting dose calculation of plan '%1' using %2")
      .arg(QString::fromUtf8(planNode->GetName())).arg(selectedEngine->name()));
    if (!cancelNote.isEmpty())
    {
      d->plainTextEdit_DoseCalculationLog->appendPlainText(tr("Note: %1").arg(cancelNote));
    }
    errorMessage = d->DoseEngineLogic->calculateDose(planNode);
  }

  bool cancelled = selectedEngine->isCancelRequested();
  if (!errorMessage.isEmpty() && newDoseVolume && !newDoseVolume->GetImageData())
  {
    // No total dose was calculated, so don't leave the empty volume in the scene.
    // Unselect it first, otherwise the combobox selects another volume (e.g. the CT) as output.
    d->MRMLNodeComboBox_DoseVolume->setCurrentNode(nullptr);
    planNode->SetAndObserveOutputTotalDoseVolumeNode(nullptr);
    this->mrmlScene()->RemoveNode(newDoseVolume);
  }
  d->RunningDoseEngine = nullptr;
  this->unlockWidgetsAfterRunning();
  d->pushButton_CalculateDose->setText(calculateButtonText);
  this->updateCalculationButtonsState();

  if (errorMessage.isEmpty())
  {
    QString message = tr("Dose calculated successfully in %1 s").arg(static_cast<double>(time.elapsed()/1000.0));
    qDebug() << Q_FUNC_INFO << ": " << message;
    d->label_CalculateDoseStatus->setText(message);
    d->plainTextEdit_DoseCalculationLog->appendPlainText(message);
  }
  else if (cancelled)
  {
    // Results of the finished beams are kept
    d->label_CalculateDoseStatus->setText(errorMessage);
    d->plainTextEdit_DoseCalculationLog->appendPlainText(errorMessage);
  }
  else
  {
    QString message = tr("ERROR: %1").arg(errorMessage);
    qCritical() << Q_FUNC_INFO << ": " << message;
    d->label_CalculateDoseStatus->setText(message);
    d->plainTextEdit_DoseCalculationLog->appendPlainText(message);
  }

  QApplication::restoreOverrideCursor();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::optimizePlanClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  // While the optimization is running, the button stops it
  if (d->RunningPlanOptimizer)
  {
    d->RunningPlanOptimizer->requestCancel();
    d->pushButton_OptimizePlan->setEnabled(false);
    QString message = tr("Stopping...");
    d->label_OptimizationStatus->setText(message);
    d->plainTextEdit_OptimizationLog->appendPlainText(message);
    return;
  }

  d->label_OptimizationStatus->setText(tr("Starting optimization..."));

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->mrmlScene());
  if (!shNode)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access subject hierarchy node";
    return;
  }

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    QString errorString(tr("No RT plan node selected"));
    d->label_OptimizationStatus->setText(errorString);
    qCritical() << Q_FUNC_INFO << ": " << errorString;
    return;
  }

  // Get selected optimizer engine
  qSlicerAbstractPlanOptimizer* selectedEngine =
    qSlicerPlanOptimizerPluginHandler::instance()->PlanOptimizerByName(planNode->GetPlanOptimizerName());
  if (!selectedEngine)
  {
    QString errorString = tr("Unable to access plan optimizer with name %1").arg(planNode->GetPlanOptimizerName() ? planNode->GetPlanOptimizerName() : "nullptr");
    d->label_OptimizationStatus->setText(errorString);
    qCritical() << Q_FUNC_INFO << ": " << errorString;
    return;
  }

  // Start timer
  QElapsedTimer time;
  time.start();
  // Set busy cursor
  QApplication::setOverrideCursor(QCursor(Qt::BusyCursor));

  // Optimize
  QString errorMessage;
  bool stopped = false;

  if (d->checkBox_InversePlanning->isChecked())
  {
    QString message = tr("Starting optimization...");
    qDebug() << Q_FUNC_INFO << ": " << message;

    // Start a fresh log for this run
    d->plainTextEdit_OptimizationLog->clear();
    d->CollapsibleButton_OptimizationLog->setCollapsed(false);
    d->plainTextEdit_OptimizationLog->appendPlainText(tr("Starting optimization of plan '%1' using %2")
      .arg(QString::fromUtf8(planNode->GetName())).arg(selectedEngine->name()));

    // Turn the button into a stop button
    d->RunningPlanOptimizer = selectedEngine;
    this->lockWidgetsWhileRunning(d->CollapsibleButton_Optimization,
      { d->pushButton_OptimizePlan, d->label_OptimizationStatus, d->CollapsibleButton_OptimizationLog });
    QString optimizeButtonText = d->pushButton_OptimizePlan->text();
    d->pushButton_OptimizePlan->setText(tr("Stop"));
    d->pushButton_OptimizePlan->setEnabled(selectedEngine->canCancel());
    d->pushButton_OptimizePlan->setToolTip(selectedEngine->canCancel()
      ? tr("Stop the optimization and show the best result so far")
      : tr("'%1' does not support stopping early").arg(selectedEngine->name()));

    errorMessage = d->PlanOptimizerLogic->optimizePlan(planNode);
    stopped = selectedEngine->isCancelRequested();

    d->RunningPlanOptimizer = nullptr;
    this->unlockWidgetsAfterRunning();
    d->pushButton_OptimizePlan->setText(optimizeButtonText);
    this->updateCalculationButtonsState();
  }

  if (errorMessage.isEmpty() && stopped)
  {
    QString message = tr("Optimization stopped after %1 s. The best result so far is shown.").arg(static_cast<double>(time.elapsed() / 1000.0));
    qDebug() << Q_FUNC_INFO << ": " << message;
    d->label_OptimizationStatus->setText(message);
    d->plainTextEdit_OptimizationLog->appendPlainText(message);
  }
  else if (errorMessage.isEmpty())
  {
    QString message = tr("Optimization calculated successfully in %1 s").arg(static_cast<double>(time.elapsed() / 1000.0));
    qDebug() << Q_FUNC_INFO << ": " << message;
    d->label_OptimizationStatus->setText(message);
    d->plainTextEdit_OptimizationLog->appendPlainText(message);
  }
  else if (stopped)
  {
    // Stopped before a result was available
    d->label_OptimizationStatus->setText(errorMessage);
    d->plainTextEdit_OptimizationLog->appendPlainText(errorMessage);
  }
  else
  {
    QString message = tr("ERROR: %1").arg(errorMessage);
    qCritical() << Q_FUNC_INFO << ": " << message;
    d->label_OptimizationStatus->setText(message);
    d->plainTextEdit_OptimizationLog->appendPlainText(message);
  }

  QApplication::restoreOverrideCursor();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::PlanOptimizerChanged(const QString& text)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid RT plan node";
    return;
  }

  if (planNode->GetPlanOptimizerName() && !text.compare(planNode->GetPlanOptimizerName()))
  {
    return;
  }

  // Get newly selected Plan Optimzer
  qSlicerAbstractPlanOptimizer* selectedEngine =
    qSlicerPlanOptimizerPluginHandler::instance()->PlanOptimizerByName(text.toUtf8().constData());
  if (!selectedEngine)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access optimization engine with name" << text;
    return;
  }

  qDebug() << "Optimization engine selection changed to " << text;
  planNode->DisableModifiedEventOn();
  planNode->SetPlanOptimizerName(selectedEngine->name().toUtf8().constData());
  planNode->DisableModifiedEventOff();

  this->updateOptimizerSettings();

  selectedEngine->setAvailableObjectives();
  d->ObjectivesTableWidget->deleteObjectivesTable();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateLeafSequencers()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    return;
  }

  // Always refill and select the plan's sequencer, as the plan may have changed even if the list did not.
  // Only sequencers of the plan's radiation mode are offered.
  QString radiationMode = QString::fromStdString(planNode->GetRadiationMode());
  QSignalBlocker blocker(d->comboBox_LeafSequencer);
  d->comboBox_LeafSequencer->clear();
  for (qSlicerAbstractLeafSequencer* sequencer : qSlicerLeafSequencerPluginHandler::instance()->registeredLeafSequencers())
  {
    if (sequencer->supportedRadiationModes().contains(radiationMode))
    {
      d->comboBox_LeafSequencer->addItem(sequencer->name());
    }
  }

  // Without a sequencer for the plan's radiation mode, there is nothing to show
  d->CollapsibleButton_LeafSequencing->setVisible(d->comboBox_LeafSequencer->count() > 0);
  if (d->comboBox_LeafSequencer->count() == 0)
  {
    this->updateLeafSequencerSettings();
    return;
  }

  // Select the plan's sequencer, or the first one if it has none
  int index = d->comboBox_LeafSequencer->findText(
    planNode->GetLeafSequencerName() ? QString::fromUtf8(planNode->GetLeafSequencerName()) : QString());
  d->comboBox_LeafSequencer->setCurrentIndex(index >= 0 ? index : 0);
  // Apply the selection, as signals are blocked
  this->leafSequencerChanged(d->comboBox_LeafSequencer->currentText());
  this->updateLeafSequencerSettings();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::leafSequencerChanged(const QString& text)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!planNode)
  {
    return;
  }
  if (planNode->GetLeafSequencerName() && text == QString::fromUtf8(planNode->GetLeafSequencerName()))
  {
    return;
  }

  qSlicerAbstractLeafSequencer* sequencer = qSlicerLeafSequencerPluginHandler::instance()->leafSequencerByName(text);
  if (!sequencer)
  {
    qCritical() << Q_FUNC_INFO << ": Failed to access leaf sequencer with name" << text;
    return;
  }

  // Remove the settings of the previous sequencer
  qSlicerAbstractLeafSequencer* previousSequencer = planNode->GetLeafSequencerName()
    ? qSlicerLeafSequencerPluginHandler::instance()->leafSequencerByName(planNode->GetLeafSequencerName()) : nullptr;
  planNode->DisableModifiedEventOn();
  if (previousSequencer)
  {
    previousSequencer->removePlanParameters(planNode);
  }
  planNode->SetLeafSequencerName(sequencer->name().toUtf8().constData());
  planNode->DisableModifiedEventOff();

  this->updateLeafSequencerSettings();
  this->updateCalculationButtonsState();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::sequencePlanClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  qSlicerAbstractLeafSequencer* sequencer = (planNode && planNode->GetLeafSequencerName())
    ? qSlicerLeafSequencerPluginHandler::instance()->leafSequencerByName(planNode->GetLeafSequencerName()) : nullptr;
  if (!sequencer)
  {
    d->label_LeafSequencingStatus->setText(tr("No leaf sequencer selected"));
    return;
  }

  QElapsedTimer time;
  time.start();
  QApplication::setOverrideCursor(QCursor(Qt::BusyCursor));

  // Messages go to the optimization log, which shows the whole inverse planning workflow
  d->CollapsibleButton_OptimizationLog->setCollapsed(false);
  d->plainTextEdit_OptimizationLog->appendPlainText(tr("Starting leaf sequencing of plan '%1' using %2")
    .arg(QString::fromUtf8(planNode->GetName())).arg(sequencer->name()));
  d->label_LeafSequencingStatus->setText(tr("Starting leaf sequencing..."));

  d->RunningLeafSequencer = sequencer;
  this->lockWidgetsWhileRunning(d->CollapsibleButton_Optimization,
    { d->label_LeafSequencingStatus, d->CollapsibleButton_OptimizationLog });
  d->pushButton_SequencePlan->setEnabled(false);

  QString errorMessage = d->LeafSequencerLogic->sequencePlan(planNode);

  d->RunningLeafSequencer = nullptr;
  this->unlockWidgetsAfterRunning();
  this->updateCalculationButtonsState();

  QString message = errorMessage.isEmpty()
    ? tr("Leaf sequencing finished in %1 s").arg(time.elapsed() / 1000.0)
    : tr("ERROR: %1").arg(errorMessage);
  if (!errorMessage.isEmpty())
  {
    qCritical() << Q_FUNC_INFO << ": " << message;
  }
  d->label_LeafSequencingStatus->setText(message);
  d->plainTextEdit_OptimizationLog->appendPlainText(message);

  QApplication::restoreOverrideCursor();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::onLeafSequencerProgressInfoUpdated(QString info)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  d->label_LeafSequencingStatus->setText(tr("Leaf sequencing in progress: ") + info);
  QApplication::processEvents();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::onProgressUpdated(double progress)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  int progressPercent = (int)(progress * 100.0);
  QString progressMessage;
  if (d->checkBox_InversePlanning->isChecked())
    progressMessage = tr("Dose influence matrix calculation in progress: %1 %").arg(progressPercent);
  else
    progressMessage = tr("Dose calculation in progress: %1 %").arg(progressPercent);
  if (!d->RunningDoseEngine || !d->RunningDoseEngine->isCancelRequested())
  {
    d->label_CalculateDoseStatus->setText(progressMessage);
  }
  QApplication::processEvents();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::clearDoseClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  d->DoseEngineLogic->removeIntermediateResults(planNode);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::onOptimizerProgressInfoUpdated(QString info)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  if (!d->RunningPlanOptimizer || !d->RunningPlanOptimizer->isCancelRequested())
  {
    d->label_OptimizationStatus->setText(tr("Optimization in progress: ") + info);
  }
  QApplication::processEvents();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::onDoseEngineLogMessageAdded(QString message)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  d->plainTextEdit_DoseCalculationLog->appendPlainText(message);
  // Dose calculation runs in the main thread, so process events to repaint the log while it is running
  QApplication::processEvents();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::onOptimizerLogMessageAdded(QString message)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  d->plainTextEdit_OptimizationLog->appendPlainText(message);
  // Optimization runs in the main thread, so process events to repaint the log while it is running
  QApplication::processEvents();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::calculateWEDClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  d->label_CalculateDoseStatus->setText(tr("Starting WED calculation..."));

  if (!this->mrmlScene())
  {
    qCritical() << Q_FUNC_INFO << ": Invalid scene";
    return;
  }

  /// GCS FIX TODO *** Implementation needs work ***

#if defined (commentout)
  vtkMRMLExternalBeamPlanningNode* paramNode = d->logic()->GetExternalBeamPlanningNode();
  if (!paramNode)
  {
    return;
  }

  // Make sure inputs were specified - only CT needed
  vtkMRMLScalarVolumeNode* referenceVolume = planNode->GetReferenceVolumeNode();
  if (!referenceVolume)
  {
    d->label_CalculateDoseStatus->setText(tr("No reference image"));
    return;
  }

  QApplication::setOverrideCursor(QCursor(Qt::BusyCursor));

  // Copy pertinent variable values from GUI to logic
  // Is this the right place for this?
  d->logic()->GetExternalBeamPlanningNode()->SetGantryAngle(d->SliderWidget_GantryAngle->value());

  // OK, we're good to go (well, not really, but let's pretend).
  // Do the actual computation in the logic object
  d->logic()->ComputeWED();

  d->label_CalculateDoseStatus->setText(tr("WED calculation done."));
  QApplication::restoreOverrideCursor();
#endif
}

//-----------------------------------------------------------------------------
bool qSlicerExternalBeamPlanningModuleWidget::setEditedNode(vtkMRMLNode* node, QString role/*=QString()*/, QString context/*=QString()*/)
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);
  Q_UNUSED(role);
  Q_UNUSED(context);
  if (vtkMRMLRTPlanNode::SafeDownCast(node))
  {
    d->MRMLNodeComboBox_RtPlan->setCurrentNode(node);
    return true;
  }
  return false;
}


//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::addObjectiveClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  d->ObjectivesTableWidget->onObjectiveAdded();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::removeObjectiveClicked()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  d->ObjectivesTableWidget->onObjectiveRemoved();
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::saveAvailableObjectives()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  // get planNode
  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());

  // get selected optimizer
  qSlicerAbstractPlanOptimizer* selectedEngine =
    qSlicerPlanOptimizerPluginHandler::instance()->PlanOptimizerByName(planNode->GetPlanOptimizerName());
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateDoseEngineSettings()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  qSlicerAbstractDoseEngine* engine = (planNode && planNode->GetDoseEngineName())
    ? qSlicerDoseEnginePluginHandler::instance()->doseEngineByName(planNode->GetDoseEngineName()) : nullptr;
  QString noSettingsToolTip = planNode ? tr("The selected dose engine has no settings") : QString();
  d->updatePlanSettingsSection(d->DoseEngineSettings, engine, planNode, noSettingsToolTip);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateOptimizerSettings()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  qSlicerAbstractPlanOptimizer* optimizer = (planNode && planNode->GetPlanOptimizerName())
    ? qSlicerPlanOptimizerPluginHandler::instance()->PlanOptimizerByName(planNode->GetPlanOptimizerName()) : nullptr;
  // Without inverse planning the tooltip of the disabled optimization section is shown instead
  QString noSettingsToolTip = (planNode && planNode->GetInversePlanFlag())
    ? tr("The selected optimizer has no settings") : QString();
  d->updatePlanSettingsSection(d->OptimizerSettings, optimizer, planNode, noSettingsToolTip);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::updateLeafSequencerSettings()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  qSlicerAbstractLeafSequencer* sequencer = (planNode && planNode->GetLeafSequencerName())
    ? qSlicerLeafSequencerPluginHandler::instance()->leafSequencerByName(planNode->GetLeafSequencerName()) : nullptr;
  // Without inverse planning the tooltip of the disabled optimization section is shown instead
  QString noSettingsToolTip = (planNode && planNode->GetInversePlanFlag())
    ? tr("The selected leaf sequencer has no settings") : QString();
  d->updatePlanSettingsSection(d->LeafSequencerSettings, sequencer, planNode, noSettingsToolTip);
}

//-----------------------------------------------------------------------------
void qSlicerExternalBeamPlanningModuleWidget::planParameterChanged()
{
  Q_D(qSlicerExternalBeamPlanningModuleWidget);

  QWidget* widget = qobject_cast<QWidget*>(this->sender());
  vtkMRMLRTPlanNode* planNode = vtkMRMLRTPlanNode::SafeDownCast(d->MRMLNodeComboBox_RtPlan->currentNode());
  if (!widget || !planNode)
  {
    return;
  }

  // The widget belongs to the dose engine, optimizer or leaf sequencer settings
  qSlicerExternalBeamPlanningModuleWidgetPrivate::PlanSettingsSection* section = nullptr;
  qSlicerAbstractPlanParameterEngine* engine = nullptr;
  if (d->DoseEngineSettings.ParameterWidgets.values().contains(widget))
  {
    section = &d->DoseEngineSettings;
    engine = planNode->GetDoseEngineName()
      ? qSlicerDoseEnginePluginHandler::instance()->doseEngineByName(planNode->GetDoseEngineName()) : nullptr;
  }
  else if (d->OptimizerSettings.ParameterWidgets.values().contains(widget))
  {
    section = &d->OptimizerSettings;
    engine = planNode->GetPlanOptimizerName()
      ? qSlicerPlanOptimizerPluginHandler::instance()->PlanOptimizerByName(planNode->GetPlanOptimizerName()) : nullptr;
  }
  else if (d->LeafSequencerSettings.ParameterWidgets.values().contains(widget))
  {
    section = &d->LeafSequencerSettings;
    engine = planNode->GetLeafSequencerName()
      ? qSlicerLeafSequencerPluginHandler::instance()->leafSequencerByName(planNode->GetLeafSequencerName()) : nullptr;
  }
  if (!section || !engine)
  {
    return;
  }

  QString name = section->ParameterWidgets.key(widget);
  QVariant value;
  if (QSpinBox* spinBox = qobject_cast<QSpinBox*>(widget))
  {
    value = spinBox->value();
  }
  else if (QDoubleSpinBox* doubleSpinBox = qobject_cast<QDoubleSpinBox*>(widget))
  {
    value = doubleSpinBox->value();
  }
  else if (QLineEdit* lineEdit = qobject_cast<QLineEdit*>(widget))
  {
    value = lineEdit->text().trimmed();
  }
  else if (QComboBox* comboBox = qobject_cast<QComboBox*>(widget))
  {
    value = comboBox->currentText();
  }
  else if (QCheckBox* checkBox = qobject_cast<QCheckBox*>(widget))
  {
    value = checkBox->isChecked();
  }

  planNode->DisableModifiedEventOn();
  engine->setPlanParameter(planNode, name, value);
  planNode->DisableModifiedEventOff();

  // Update which settings are shown, e.g. the solver specific ones when the solver changes
  d->updatePlanParameterVisibility(*section, engine, planNode);

  // A setting can decide whether the plan can be sequenced, e.g. the leaf width
  this->updateCalculationButtonsState();
}
