/*==============================================================================

  Program: 3D Slicer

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
#include "qSlicerScriptedLeafSequencer.h"

// Beams includes
#include "vtkMRMLRTPlanNode.h"

// SlicerQt includes
#include "qSlicerScriptedUtils_p.h"

// PythonQt includes
#include <PythonQt.h>

// VTK includes
#include <vtkPythonUtil.h>

// Qt includes
#include <QDebug>
#include <QFileInfo>

//-----------------------------------------------------------------------------
class qSlicerScriptedLeafSequencerPrivate
{
public:
  typedef qSlicerScriptedLeafSequencerPrivate Self;
  qSlicerScriptedLeafSequencerPrivate();
  virtual ~qSlicerScriptedLeafSequencerPrivate();

  enum {
    SequencePlanUsingSequencerMethod = 0,
    SequencingUnavailableReasonMethod,
    UpdatePlanParametersMethod,
    };

  mutable qSlicerPythonCppAPI PythonCppAPI;

  QString PythonSource;
};

//-----------------------------------------------------------------------------
// qSlicerScriptedLeafSequencerPrivate methods

//-----------------------------------------------------------------------------
qSlicerScriptedLeafSequencerPrivate::qSlicerScriptedLeafSequencerPrivate()
{
  this->PythonCppAPI.declareMethod(Self::SequencePlanUsingSequencerMethod, "sequencePlanUsingSequencer");
  this->PythonCppAPI.declareMethod(Self::SequencingUnavailableReasonMethod, "sequencingUnavailableReason");
  this->PythonCppAPI.declareMethod(Self::UpdatePlanParametersMethod, "updatePlanParameters");
}

//-----------------------------------------------------------------------------
qSlicerScriptedLeafSequencerPrivate::~qSlicerScriptedLeafSequencerPrivate() = default;

//-----------------------------------------------------------------------------
// qSlicerScriptedLeafSequencer methods

//-----------------------------------------------------------------------------
qSlicerScriptedLeafSequencer::qSlicerScriptedLeafSequencer(QObject* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerScriptedLeafSequencerPrivate)
{
  this->m_Name = QString("UnnamedScriptedLeafSequencer");
}

//-----------------------------------------------------------------------------
qSlicerScriptedLeafSequencer::~qSlicerScriptedLeafSequencer() = default;

//-----------------------------------------------------------------------------
QString qSlicerScriptedLeafSequencer::pythonSource() const
{
  Q_D(const qSlicerScriptedLeafSequencer);
  return d->PythonSource;
}

//-----------------------------------------------------------------------------
bool qSlicerScriptedLeafSequencer::setPythonSource(const QString newPythonSource)
{
  Q_D(qSlicerScriptedLeafSequencer);

  if (!Py_IsInitialized())
  {
    return false;
  }
  if (!newPythonSource.endsWith(".py") && !newPythonSource.endsWith(".pyc"))
  {
    return false;
  }

  // The class name is the module name, with "LeafSequencer" appended if it does not end with it
  QString moduleName = QFileInfo(newPythonSource).baseName();
  QString className = moduleName;
  if (!moduleName.endsWith("LeafSequencer"))
  {
    className.append("LeafSequencer");
  }

  // Get a reference to the main module and global dictionary
  PyObject* mainModule = PyImport_AddModule("__main__");
  PyObject* globalDict = PyModule_GetDict(mainModule);

  // Prefix module name with "LeafSequencers." for correct Python module import, without it the import would not work
  QByteArray fullModuleName = "LeafSequencers." + moduleName.toUtf8();

  // Get a reference (or create if needed) the <moduleName> python module
  PyObject* module = PyImport_AddModule(fullModuleName.constData());

  // Get a reference to the python module class to instantiate
  PythonQtObjectPtr classToInstantiate;
  if (PyObject_HasAttrString(module, className.toUtf8()))
  {
    classToInstantiate.setNewRef(PyObject_GetAttrString(module, className.toUtf8()));
  }
  if (!classToInstantiate)
  {
    PythonQtObjectPtr localDict;
    localDict.setNewRef(PyDict_New());
    if (!qSlicerScriptedUtils::loadSourceAsModule(moduleName, newPythonSource, globalDict, localDict))
    {
      return false;
    }
    if (PyObject_HasAttrString(module, className.toUtf8()))
    {
      classToInstantiate.setNewRef(PyObject_GetAttrString(module, className.toUtf8()));
    }
  }
  if (!classToInstantiate)
  {
    PythonQt::self()->handleError();
    PyErr_SetString(PyExc_RuntimeError,
                    QString("qSlicerScriptedLeafSequencer::setPythonSource - "
                            "Failed to load scripted leaf sequencer: "
                            "class %1 was not found in %2").arg(className).arg(newPythonSource).toUtf8());
    PythonQt::self()->handleError();
    return false;
  }

  d->PythonCppAPI.setObjectName(className);
  PyObject* self = d->PythonCppAPI.instantiateClass(this, className, classToInstantiate);
  if (!self)
  {
    return false;
  }

  d->PythonSource = newPythonSource;

  if (!qSlicerScriptedUtils::setModuleAttribute("slicer", className, self))
  {
    qCritical() << "Failed to set" << ("slicer." + className);
  }
  return true;
}

//-----------------------------------------------------------------------------
PyObject* qSlicerScriptedLeafSequencer::self() const
{
  Q_D(const qSlicerScriptedLeafSequencer);
  return d->PythonCppAPI.pythonSelf();
}

//-----------------------------------------------------------------------------
void qSlicerScriptedLeafSequencer::setName(QString name)
{
  this->m_Name = name;
}

//-----------------------------------------------------------------------------
void qSlicerScriptedLeafSequencer::setSupportedRadiationModes(QStringList supportedRadiationModes)
{
  this->m_SupportedRadiationModes = supportedRadiationModes;
}

//-----------------------------------------------------------------------------
QString qSlicerScriptedLeafSequencer::sequencePlanUsingSequencer(vtkMRMLRTPlanNode* planNode)
{
  Q_D(const qSlicerScriptedLeafSequencer);
  PyObject* arguments = PyTuple_New(1);
  PyTuple_SET_ITEM(arguments, 0, vtkPythonUtil::GetObjectFromPointer(planNode));
  qDebug() << d->PythonSource << ": Calling sequencePlanUsingSequencer from Python leaf sequencer";
  PyObject* result = d->PythonCppAPI.callMethod(d->SequencePlanUsingSequencerMethod, arguments);
  Py_DECREF(arguments);
  if (!result)
  {
    qCritical() << d->PythonSource << ": Failed to call mandatory sequencePlanUsingSequencer method! If it is implemented, please see python output for errors.";
    // Return an error, otherwise a Python exception would be reported as a successful sequencing
    return tr("Python leaf sequencer failed. See the log or the error log for details.");
  }

  // Parse result
  QString errorMessage;
  if (PyUnicode_Check(result))
  {
    errorMessage = QString::fromUtf8(PyUnicode_AsUTF8(result));
  }
  else
  {
    qWarning() << d->PythonSource << ": Function 'sequencePlanUsingSequencer' is expected to return a string!";
  }
  Py_DECREF(result);
  return errorMessage;
}

//-----------------------------------------------------------------------------
QString qSlicerScriptedLeafSequencer::sequencingUnavailableReason(vtkMRMLRTPlanNode* planNode)
{
  Q_D(qSlicerScriptedLeafSequencer);

  QString reason = Superclass::sequencingUnavailableReason(planNode);
  if (!reason.isEmpty())
  {
    return reason;
  }

  PyObject* arguments = PyTuple_New(1);
  PyTuple_SET_ITEM(arguments, 0, vtkPythonUtil::GetObjectFromPointer(planNode));
  PyObject* result = d->PythonCppAPI.callMethod(d->SequencingUnavailableReasonMethod, arguments);
  Py_DECREF(arguments);
  // Not implemented or failed: the sequencer reports its error when sequencing
  if (result && PyUnicode_Check(result))
  {
    reason = QString::fromUtf8(PyUnicode_AsUTF8(result));
  }
  Py_XDECREF(result);
  return reason;
}

//-----------------------------------------------------------------------------
bool qSlicerScriptedLeafSequencer::updatePlanParameters(vtkMRMLRTPlanNode* planNode)
{
  Q_D(qSlicerScriptedLeafSequencer);
  PyObject* arguments = PyTuple_New(1);
  PyTuple_SET_ITEM(arguments, 0, vtkPythonUtil::GetObjectFromPointer(planNode));
  PyObject* result = d->PythonCppAPI.callMethod(d->UpdatePlanParametersMethod, arguments);
  Py_DECREF(arguments);
  // Changed only if True was returned. False also if the method is not implemented, or if it failed.
  bool changed = result && PyObject_IsTrue(result) == 1;
  Py_XDECREF(result);
  return changed;
}
