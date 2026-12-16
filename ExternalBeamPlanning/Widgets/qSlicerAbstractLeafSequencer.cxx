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
#include "qSlicerAbstractLeafSequencer.h"

// Beams includes
#include "vtkMRMLRTBeamNode.h"
#include "vtkMRMLRTPlanNode.h"

// Qt includes
#include <QDebug>

//----------------------------------------------------------------------------
qSlicerAbstractLeafSequencer::qSlicerAbstractLeafSequencer(QObject* parent)
  : Superclass("LeafSequencer", parent)
{
}

//----------------------------------------------------------------------------
qSlicerAbstractLeafSequencer::~qSlicerAbstractLeafSequencer() = default;

//----------------------------------------------------------------------------
QString qSlicerAbstractLeafSequencer::name() const
{
  if (this->m_Name.isEmpty())
  {
    qCritical() << Q_FUNC_INFO << ": Empty leaf sequencer name!";
  }
  return this->m_Name;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractLeafSequencer::setName(QString name)
{
  Q_UNUSED(name);
  qCritical() << Q_FUNC_INFO << ": Cannot set leaf sequencer name by method, only in constructor!";
}

//----------------------------------------------------------------------------
QStringList qSlicerAbstractLeafSequencer::supportedRadiationModes() const
{
  return this->m_SupportedRadiationModes;
}

//-----------------------------------------------------------------------------
void qSlicerAbstractLeafSequencer::setSupportedRadiationModes(QStringList supportedRadiationModes)
{
  Q_UNUSED(supportedRadiationModes);
  qCritical() << Q_FUNC_INFO << ": Cannot set supportedRadiationModes by method, only in constructor!";
}

//----------------------------------------------------------------------------
QString qSlicerAbstractLeafSequencer::sequencingUnavailableReason(vtkMRMLRTPlanNode* planNode)
{
  if (!planNode)
  {
    return tr("No plan selected");
  }
  QString radiationMode = QString::fromStdString(planNode->GetRadiationMode());
  if (!this->m_SupportedRadiationModes.contains(radiationMode))
  {
    return tr("%1 cannot sequence plans of radiation mode '%2'").arg(this->name()).arg(radiationMode);
  }

  std::vector<vtkMRMLRTBeamNode*> beams;
  planNode->GetBeams(beams);
  if (beams.empty())
  {
    return tr("The plan contains no beams");
  }

  QStringList beamsWithoutFluence;
  for (vtkMRMLRTBeamNode* beam : beams)
  {
    if (!beam->HasOptimizedFluence())
    {
      beamsWithoutFluence << QString::fromUtf8(beam->GetName());
    }
  }
  if (!beamsWithoutFluence.isEmpty())
  {
    return tr("No optimized fluence for beams: %1. Optimize the plan first.").arg(beamsWithoutFluence.join(", "));
  }
  return QString();
}

//----------------------------------------------------------------------------
QString qSlicerAbstractLeafSequencer::sequencePlan(vtkMRMLRTPlanNode* planNode)
{
  QString errorMessage = this->sequencingUnavailableReason(planNode);
  if (!errorMessage.isEmpty())
  {
    return errorMessage;
  }

  // Store all parameters in the plan, so the scene records the values used
  this->setMissingPlanParametersToDefault(planNode);

  return this->sequencePlanUsingSequencer(planNode);
}
