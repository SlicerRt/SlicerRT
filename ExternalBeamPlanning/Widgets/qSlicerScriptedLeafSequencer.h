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

#ifndef __qSlicerScriptedLeafSequencer_h
#define __qSlicerScriptedLeafSequencer_h

// ExternalBeamPlanning includes
#include "qSlicerExternalBeamPlanningModuleWidgetsExport.h"
#include "qSlicerAbstractLeafSequencer.h"

// Forward Declare PyObject*
#ifndef PyObject_HEAD
struct _object;
typedef _object PyObject;
#endif
class qSlicerScriptedLeafSequencerPrivate;

/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
/// \brief Scripted abstract engine for implementing leaf sequencers in python
///
/// This class provides an interface to leaf sequencers implemented in python.
/// USAGE: Subclass AbstractScriptedLeafSequencer in the LeafSequencers Python package
///   and add its name to the list in LeafSequencers/__init__.py, then the module
///   registers it by creating this class and setting the python source.
///
class Q_SLICER_MODULE_EXTERNALBEAMPLANNING_WIDGETS_EXPORT qSlicerScriptedLeafSequencer
  : public qSlicerAbstractLeafSequencer
{
  Q_OBJECT

public:
  typedef qSlicerAbstractLeafSequencer Superclass;
  qSlicerScriptedLeafSequencer(QObject* parent = nullptr);
  ~qSlicerScriptedLeafSequencer() override;

  Q_INVOKABLE QString pythonSource()const;

  /// Set python source for the implemented sequencer
  /// \param newPythonSource Python file path
  Q_INVOKABLE bool setPythonSource(const QString newPythonSource);

  /// Convenience method allowing to retrieve the associated scripted instance
  Q_INVOKABLE PyObject* self() const;

  /// Set the name property value.
  /// \sa name
  void setName(QString name) override;

  /// Set the supported radiation modes
  /// \sa supportedRadiationModes
  void setSupportedRadiationModes(QStringList supportedRadiationModes) override;

  /// Checks of the base class, then sequencingUnavailableReason of the Python sequencer (optional)
  QString sequencingUnavailableReason(vtkMRMLRTPlanNode* planNode) override;

  /// Call updatePlanParameters of the Python sequencer (optional)
  bool updatePlanParameters(vtkMRMLRTPlanNode* planNode) override;

// Leaf sequencing related functions
protected:
  /// Sequence a plan. Called by \sa sequencePlan that performs actions generic
  /// to any leaf sequencer before sequencing.
  /// Calls sequencePlanUsingSequencer of the Python sequencer.
  ///
  /// \param planNode Plan whose optimized fluence is sequenced
  /// \return Error message. Empty string on success
  QString sequencePlanUsingSequencer(vtkMRMLRTPlanNode* planNode) override;

protected:
  QScopedPointer<qSlicerScriptedLeafSequencerPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerScriptedLeafSequencer);
  Q_DISABLE_COPY(qSlicerScriptedLeafSequencer);
};

#endif
