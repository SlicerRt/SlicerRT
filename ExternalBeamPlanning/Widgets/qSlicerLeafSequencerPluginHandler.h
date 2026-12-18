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

#ifndef __qSlicerLeafSequencerPluginHandler_h
#define __qSlicerLeafSequencerPluginHandler_h

// ExternalBeamPlanning includes
#include "qSlicerExternalBeamPlanningModuleWidgetsExport.h"

// Qt includes
#include <QObject>
#include <QList>

class qSlicerAbstractLeafSequencer;

/// \ingroup SlicerRt_QtModules_ExternalBeamPlanning
/// \class qSlicerLeafSequencerPluginHandler
/// \brief Singleton class managing the leaf sequencer plugins for external beam planning
class Q_SLICER_MODULE_EXTERNALBEAMPLANNING_WIDGETS_EXPORT qSlicerLeafSequencerPluginHandler : public QObject
{
  Q_OBJECT

public:
  typedef QList<qSlicerAbstractLeafSequencer*> LeafSequencerListType;

  /// Instance getter for the singleton class
  Q_INVOKABLE static qSlicerLeafSequencerPluginHandler* instance();

  /// Allows cleanup of the singleton at application exit
  static void setInstance(qSlicerLeafSequencerPluginHandler* instance);

public:
  /// Add a leaf sequencer. The handler takes ownership of it.
  /// \return False if the sequencer is invalid or one with the same name is registered
  Q_INVOKABLE bool registerLeafSequencer(qSlicerAbstractLeafSequencer* sequencer);

  /// Get leaf sequencer by its name
  Q_INVOKABLE qSlicerAbstractLeafSequencer* leafSequencerByName(QString name);

  /// Get all registered leaf sequencers
  Q_INVOKABLE LeafSequencerListType registeredLeafSequencers();

protected:
  /// Registered leaf sequencers
  LeafSequencerListType m_RegisteredLeafSequencers;

public:
  /// Private constructor made public to enable python wrapping
  /// IMPORTANT: Should not be used for creating the handler! Use instance() instead.
  qSlicerLeafSequencerPluginHandler(QObject* parent=nullptr);

  /// Private destructor made public to enable python wrapping
  ~qSlicerLeafSequencerPluginHandler() override;

private:
  Q_DISABLE_COPY(qSlicerLeafSequencerPluginHandler);
  friend class qSlicerLeafSequencerPluginHandlerCleanup;

private:
  /// Instance of the singleton
  static qSlicerLeafSequencerPluginHandler* m_Instance;
};

#endif
