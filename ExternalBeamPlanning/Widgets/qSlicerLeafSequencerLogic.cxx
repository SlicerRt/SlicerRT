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
#include "qSlicerLeafSequencerLogic.h"
#include "qSlicerLeafSequencerPluginHandler.h"
#include "qSlicerAbstractLeafSequencer.h"

// Beams includes
#include "vtkMRMLRTPlanNode.h"

//----------------------------------------------------------------------------
qSlicerLeafSequencerLogic::qSlicerLeafSequencerLogic(QObject* parent)
  : QObject(parent)
{
}

//----------------------------------------------------------------------------
qSlicerLeafSequencerLogic::~qSlicerLeafSequencerLogic() = default;

//-----------------------------------------------------------------------------
QString qSlicerLeafSequencerLogic::sequencePlan(vtkMRMLRTPlanNode* planNode)
{
  if (!planNode || !planNode->GetScene())
  {
    return tr("Invalid MRML scene or RT plan node");
  }
  qSlicerAbstractLeafSequencer* sequencer = planNode->GetLeafSequencerName()
    ? qSlicerLeafSequencerPluginHandler::instance()->leafSequencerByName(planNode->GetLeafSequencerName()) : nullptr;
  if (!sequencer)
  {
    return tr("Unable to access leaf sequencer with name %1")
      .arg(planNode->GetLeafSequencerName() ? planNode->GetLeafSequencerName() : "nullptr");
  }

  // Forward the messages of the sequencer while it runs
  connect(sequencer, SIGNAL(progressInfoUpdated(QString)), this, SIGNAL(progressInfoUpdated(QString)));
  connect(sequencer, SIGNAL(logMessageAdded(QString)), this, SIGNAL(logMessageAdded(QString)));

  QString errorMessage = sequencer->sequencePlan(planNode);

  disconnect(sequencer, SIGNAL(progressInfoUpdated(QString)), this, SIGNAL(progressInfoUpdated(QString)));
  disconnect(sequencer, SIGNAL(logMessageAdded(QString)), this, SIGNAL(logMessageAdded(QString)));

  return errorMessage;
}
