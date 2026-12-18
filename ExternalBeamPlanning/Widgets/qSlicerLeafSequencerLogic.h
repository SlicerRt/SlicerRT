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

#ifndef __qSlicerLeafSequencerLogic_h
#define __qSlicerLeafSequencerLogic_h

// ExternalBeamPlanning includes
#include "qSlicerExternalBeamPlanningModuleWidgetsExport.h"

// Qt includes
#include <QObject>

class vtkMRMLRTPlanNode;

/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
/// \brief Runs the leaf sequencer selected in a plan and forwards its messages
class Q_SLICER_MODULE_EXTERNALBEAMPLANNING_WIDGETS_EXPORT qSlicerLeafSequencerLogic : public QObject
{
  Q_OBJECT

public:
  typedef QObject Superclass;
  /// Constructor
  explicit qSlicerLeafSequencerLogic(QObject* parent = nullptr);
  /// Destructor
  ~qSlicerLeafSequencerLogic() override;

  /// Sequence the optimized fluence of a plan with the plan's leaf sequencer
  /// \return Error message. Empty string on success
  Q_INVOKABLE QString sequencePlan(vtkMRMLRTPlanNode* planNode);

signals:
  /// Short status text of the running sequencer
  void progressInfoUpdated(QString info);
  /// Message of the running sequencer for the log
  void logMessageAdded(QString message);

private:
  Q_DISABLE_COPY(qSlicerLeafSequencerLogic);
};

#endif
