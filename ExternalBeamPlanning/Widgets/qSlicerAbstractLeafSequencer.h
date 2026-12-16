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

#ifndef __qSlicerAbstractLeafSequencer_h
#define __qSlicerAbstractLeafSequencer_h

// ExternalBeamPlanning includes
#include "qSlicerExternalBeamPlanningModuleWidgetsExport.h"
#include "qSlicerAbstractPlanParameterEngine.h"

class vtkMRMLRTPlanNode;

/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
/// \brief Abstract leaf sequencer, base class of the leaf sequencer plugins of the External Beam Planning module
///
/// A leaf sequencer converts the optimized fluence stored on the beams of a plan
/// (vtkMRMLRTBeamNode::GetOptimizedFluence) into deliverable MLC segments.
class Q_SLICER_MODULE_EXTERNALBEAMPLANNING_WIDGETS_EXPORT qSlicerAbstractLeafSequencer : public qSlicerAbstractPlanParameterEngine
{
  Q_OBJECT

  /// Name of the leaf sequencer. Cannot be empty.
  Q_PROPERTY(QString name READ name WRITE setName)
  /// Radiation modes of plans the sequencer can sequence (e.g. "photons")
  Q_PROPERTY(QStringList supportedRadiationModes READ supportedRadiationModes WRITE setSupportedRadiationModes)

public:
  typedef qSlicerAbstractPlanParameterEngine Superclass;
  /// Constructor
  explicit qSlicerAbstractLeafSequencer(QObject* parent=nullptr);
  /// Destructor
  ~qSlicerAbstractLeafSequencer() override;

  /// Get leaf sequencer name
  QString name()const override;
  /// Set the name of the leaf sequencer
  /// NOTE: name must be defined in constructor in C++ sequencers, this can only be used in python scripted ones
  virtual void setName(QString name);

  /// Radiation modes of plans the sequencer can sequence. The module hides the leaf sequencing
  /// section for plans that no sequencer supports.
  QStringList supportedRadiationModes()const;
  /// Set the supported radiation modes
  /// NOTE: must be defined in constructor in C++ sequencers, this can only be used in python scripted ones
  virtual void setSupportedRadiationModes(QStringList supportedRadiationModes);

  /// Reason why the plan cannot be sequenced, empty if it can. Checks the radiation mode and that each
  /// beam has an optimized fluence. Subclasses add their own requirements.
  Q_INVOKABLE virtual QString sequencingUnavailableReason(vtkMRMLRTPlanNode* planNode);

  /// Sequence the optimized fluence of a plan
  /// \param planNode Plan whose optimized fluence is sequenced
  /// \return Error message. Empty string on success
  Q_INVOKABLE QString sequencePlan(vtkMRMLRTPlanNode* planNode);

signals:
  /// Short status text shown next to the Sequence button
  void progressInfoUpdated(QString info);
  /// Message for the log of the module
  void logMessageAdded(QString message);

protected:
  /// Sequence a plan. Called by \sa sequencePlan that performs actions generic
  /// to any leaf sequencer before sequencing, e.g. the checks of \sa sequencingUnavailableReason.
  /// This is the method that needs to be implemented in each sequencer.
  ///
  /// \param planNode Plan whose optimized fluence is sequenced
  /// \return Error message. Empty string on success
  virtual QString sequencePlanUsingSequencer(vtkMRMLRTPlanNode* planNode) = 0;

protected:
  /// Name of the sequencer. Must be set in the sequencer constructor
  QString m_Name;
  /// Radiation modes the sequencer supports \sa supportedRadiationModes
  QStringList m_SupportedRadiationModes;

private:
  Q_DISABLE_COPY(qSlicerAbstractLeafSequencer);
};

#endif
