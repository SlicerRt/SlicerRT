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
#include "qSlicerLeafSequencerPluginHandler.h"
#include "qSlicerAbstractLeafSequencer.h"

// Qt includes
#include <QDebug>

//----------------------------------------------------------------------------
qSlicerLeafSequencerPluginHandler* qSlicerLeafSequencerPluginHandler::m_Instance = nullptr;

//----------------------------------------------------------------------------
/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
class qSlicerLeafSequencerPluginHandlerCleanup
{
public:
  inline void use() { };

  ~qSlicerLeafSequencerPluginHandlerCleanup()
  {
    if (qSlicerLeafSequencerPluginHandler::m_Instance)
    {
      qSlicerLeafSequencerPluginHandler::setInstance(nullptr);
    }
  }
};
static qSlicerLeafSequencerPluginHandlerCleanup qSlicerLeafSequencerPluginHandlerCleanupGlobal;

//-----------------------------------------------------------------------------
qSlicerLeafSequencerPluginHandler* qSlicerLeafSequencerPluginHandler::instance()
{
  if (!qSlicerLeafSequencerPluginHandler::m_Instance)
  {
    qSlicerLeafSequencerPluginHandlerCleanupGlobal.use();
    qSlicerLeafSequencerPluginHandler::m_Instance = new qSlicerLeafSequencerPluginHandler();
  }
  return qSlicerLeafSequencerPluginHandler::m_Instance;
}

//-----------------------------------------------------------------------------
void qSlicerLeafSequencerPluginHandler::setInstance(qSlicerLeafSequencerPluginHandler* instance)
{
  if (qSlicerLeafSequencerPluginHandler::m_Instance == instance)
  {
    return;
  }
  delete qSlicerLeafSequencerPluginHandler::m_Instance;
  qSlicerLeafSequencerPluginHandler::m_Instance = instance;
}

//-----------------------------------------------------------------------------
qSlicerLeafSequencerPluginHandler::qSlicerLeafSequencerPluginHandler(QObject* parent)
  : QObject(parent)
{
}

//-----------------------------------------------------------------------------
qSlicerLeafSequencerPluginHandler::~qSlicerLeafSequencerPluginHandler()
{
  for (qSlicerAbstractLeafSequencer* sequencer : this->m_RegisteredLeafSequencers)
  {
    delete sequencer;
  }
  this->m_RegisteredLeafSequencers.clear();
}

//---------------------------------------------------------------------------
bool qSlicerLeafSequencerPluginHandler::registerLeafSequencer(qSlicerAbstractLeafSequencer* sequencerToRegister)
{
  if (!sequencerToRegister)
  {
    qCritical() << Q_FUNC_INFO << ": Invalid leaf sequencer to register";
    return false;
  }
  if (sequencerToRegister->name().isEmpty())
  {
    qCritical() << Q_FUNC_INFO << ": Leaf sequencer cannot be registered with empty name";
    return false;
  }

  for (qSlicerAbstractLeafSequencer* sequencer : this->m_RegisteredLeafSequencers)
  {
    if (sequencerToRegister->name() == sequencer->name())
    {
      return false;
    }
  }

  this->m_RegisteredLeafSequencers << sequencerToRegister;
  return true;
}

//----------------------------------------------------------------------------
qSlicerAbstractLeafSequencer* qSlicerLeafSequencerPluginHandler::leafSequencerByName(QString name)
{
  if (name.isEmpty())
  {
    return nullptr;
  }

  for (qSlicerAbstractLeafSequencer* sequencer : this->m_RegisteredLeafSequencers)
  {
    if (sequencer->name() == name)
    {
      return sequencer;
    }
  }

  qWarning() << Q_FUNC_INFO << ": Leaf sequencer named" << name << "cannot be found";
  return nullptr;
}

//----------------------------------------------------------------------------
qSlicerLeafSequencerPluginHandler::LeafSequencerListType qSlicerLeafSequencerPluginHandler::registeredLeafSequencers()
{
  return this->m_RegisteredLeafSequencers;
}
