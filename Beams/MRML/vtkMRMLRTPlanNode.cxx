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

// Beams includes
#include "vtkMRMLRTPlanNode.h"
#include "vtkMRMLRTBeamNode.h"
#include "vtkMRMLRTIonBeamNode.h"
#include "vtkMRMLRTIonRangeShifterNode.h"

// MRML includes
#include <vtkMRMLI18N.h>
#include <vtkMRMLModelNode.h>
#include <vtkMRMLSubjectHierarchyNode.h>
#include <vtkMRMLSubjectHierarchyConstants.h>
#include <vtkMRMLMarkupsFiducialNode.h>
#include <vtkMRMLSegmentationNode.h>
#include <vtkSlicerSegmentationsModuleLogic.h>
#include <vtkMRMLScalarVolumeNode.h>
#include <vtkMRMLTableNode.h>

// Sequences includes
#include <vtkMRMLSequenceBrowserNode.h>
#include <vtkMRMLSequenceNode.h>

// VTK includes
#include <vtkCollection.h>
#include <vtkDataArray.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkSmartPointer.h>
#include <vtkVariant.h>

//------------------------------------------------------------------------------
const char* vtkMRMLRTPlanNode::ISOCENTER_FIDUCIAL_NAME = "Isocenter";
const int vtkMRMLRTPlanNode::ISOCENTER_FIDUCIAL_INDEX = 0;

//------------------------------------------------------------------------------
static const char* REFERENCE_VOLUME_REFERENCE_ROLE = "referenceVolumeRef";
static const char* SEGMENTATION_REFERENCE_ROLE = "segmentationRef";
static const char* POIS_MARKUPS_REFERENCE_ROLE = "posMarkupsRef";
static const char* OUTPUT_TOTAL_DOSE_VOLUME_REFERENCE_ROLE = "outputTotalDoseVolumeRef";
static const char* DOSE_REFERENCE_TABLE_ROLE = "doseReferenceTableRef";

//------------------------------------------------------------------------------
vtkMRMLNodeNewMacro(vtkMRMLRTPlanNode);

//----------------------------------------------------------------------------
vtkMRMLRTPlanNode::vtkMRMLRTPlanNode()
{
  // Ensure the node shows up in subject hierarchy. Otherwise there is a crash.
  this->HideFromEditorsOff();
}

//----------------------------------------------------------------------------
vtkMRMLRTPlanNode::~vtkMRMLRTPlanNode()
{
  this->TargetSegmentIDs.clear();
  this->SetBodySegmentID(nullptr);
  this->SetDoseEngineName(nullptr);
  this->SetPlanOptimizerName(nullptr);
  this->SetLeafSequencerName(nullptr);
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::WriteXML(ostream& of, int nIndent)
{
  Superclass::WriteXML(of, nIndent);

  // Write all MRML node attributes into output stream
  vtkMRMLWriteXMLBeginMacro(of);
  vtkMRMLWriteXMLIntMacro(NextBeamNumber, NextBeamNumber);
  vtkMRMLWriteXMLStdStringVectorMacro(TargetSegmentIDs, TargetSegmentIDs, std::vector);
  vtkMRMLWriteXMLStringMacro(BodySegmentID, BodySegmentID);
  vtkMRMLWriteXMLStringMacro(DoseEngineName, DoseEngineName);
  vtkMRMLWriteXMLStringMacro(PlanOptimizerName, PlanOptimizerName);
  vtkMRMLWriteXMLStringMacro(LeafSequencerName, LeafSequencerName);
  vtkMRMLWriteXMLFloatMacro(RxDose, RxDose);
  vtkMRMLWriteXMLIntMacro(IsocenterSpecification, IsocenterSpecification);
  vtkMRMLWriteXMLVectorMacro(DoseGridSpacing, DoseGridSpacing, double, 3);
  vtkMRMLWriteXMLBooleanMacro(IonPlanFlag, IonPlanFlag);
  vtkMRMLWriteXMLStdStringMacro(RadiationMode, RadiationMode);
  vtkMRMLWriteXMLIntMacro(NumberOfFractions, NumberOfFractions);
  vtkMRMLWriteXMLEndMacro();
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::ReadXMLAttributes(const char** atts)
{
  vtkMRMLNode::ReadXMLAttributes(atts);

  // Read all MRML node attributes from two arrays of names and values
  vtkMRMLReadXMLBeginMacro(atts);
  vtkMRMLReadXMLIntMacro(NextBeamNumber, NextBeamNumber);
  vtkMRMLReadXMLStdStringVectorMacro(TargetSegmentIDs, TargetSegmentIDs, std::vector);
  vtkMRMLReadXMLStringMacro(BodySegmentID, BodySegmentID);
  vtkMRMLReadXMLStringMacro(DoseEngineName, DoseEngineName);
  vtkMRMLReadXMLStringMacro(PlanOptimizerName, PlanOptimizerName);
  vtkMRMLReadXMLStringMacro(LeafSequencerName, LeafSequencerName);
  vtkMRMLReadXMLFloatMacro(RxDose, RxDose);
  vtkMRMLReadXMLIntMacro(IsocenterSpecification, IsocenterSpecification);
  vtkMRMLReadXMLVectorMacro(DoseGridSpacing, DoseGridSpacing, double, 3);
  vtkMRMLReadXMLBooleanMacro(IonPlanFlag, IonPlanFlag);
  vtkMRMLReadXMLStdStringMacro(RadiationMode, RadiationMode);
  vtkMRMLReadXMLIntMacro(NumberOfFractions, NumberOfFractions);
  vtkMRMLReadXMLEndMacro();
}

//----------------------------------------------------------------------------
// Copy the node's attributes to this object.
// Does NOT copy: ID, FilePrefix, Name, VolumeID
void vtkMRMLRTPlanNode::Copy(vtkMRMLNode *anode)
{
  Superclass::Copy(anode);

  vtkMRMLRTPlanNode* node = vtkMRMLRTPlanNode::SafeDownCast(anode);
  if (!node)
  {
    return;
  }

  this->DisableModifiedEventOn();

  vtkMRMLCopyBeginMacro(node);
  vtkMRMLCopyStdStringVectorMacro(TargetSegmentIDs);
  vtkMRMLCopyStringMacro(BodySegmentID);
  vtkMRMLCopyIntMacro(IsocenterSpecification);
  vtkMRMLCopyIntMacro(NextBeamNumber);
  vtkMRMLCopyStringMacro(DoseEngineName);
  vtkMRMLCopyStringMacro(PlanOptimizerName);
  vtkMRMLCopyStringMacro(LeafSequencerName);
  vtkMRMLCopyVectorMacro(DoseGridSpacing, double, 3);
  vtkMRMLCopyBooleanMacro(IonPlanFlag);
  vtkMRMLCopyStdStringMacro(RadiationMode);
  vtkMRMLCopyIntMacro(NumberOfFractions);
  vtkMRMLCopyEndMacro();

  // Copy beams
  this->RemoveAllBeams();

  std::vector<vtkMRMLRTBeamNode*> beams;
  this->GetBeams(beams);
  for (std::vector<vtkMRMLRTBeamNode*>::iterator beamIt = beams.begin(); beamIt != beams.end(); ++beamIt)
  {
    vtkMRMLRTBeamNode* beamNode = (*beamIt);
    vtkNew<vtkMRMLRTBeamNode> beamNodeCopy;
    this->GetScene()->AddNode(beamNodeCopy);
    beamNodeCopy->Copy(beamNode);
  }

  this->DisableModifiedEventOff();
  this->InvokePendingModifiedEvent();
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::CopyContent(vtkMRMLNode *anode, bool deepCopy/*=true*/)
{
  MRMLNodeModifyBlocker blocker(this);
  Superclass::CopyContent(anode, deepCopy);

  vtkMRMLRTPlanNode* node = vtkMRMLRTPlanNode::SafeDownCast(anode);
  if (!node)
  {
    return;
  }

  vtkMRMLCopyBeginMacro(node);
  vtkMRMLCopyFloatMacro(RxDose);
  vtkMRMLCopyStdStringVectorMacro(TargetSegmentIDs);
  vtkMRMLCopyStringMacro(BodySegmentID);
  vtkMRMLCopyIntMacro(IsocenterSpecification);
  vtkMRMLCopyIntMacro(NextBeamNumber);
  vtkMRMLCopyStringMacro(DoseEngineName);
  vtkMRMLCopyStringMacro(PlanOptimizerName);
  vtkMRMLCopyStringMacro(LeafSequencerName);
  vtkMRMLCopyVectorMacro(DoseGridSpacing, double, 3);
  vtkMRMLCopyBooleanMacro(IonPlanFlag);
  vtkMRMLCopyStdStringMacro(RadiationMode);
  vtkMRMLCopyIntMacro(NumberOfFractions);
  vtkMRMLCopyEndMacro();
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::PrintSelf(ostream& os, vtkIndent indent)
{
  Superclass::PrintSelf(os,indent);

  vtkMRMLPrintBeginMacro(os, indent);
  vtkMRMLPrintIntMacro(NextBeamNumber);
  vtkMRMLPrintStdStringVectorMacro(TargetSegmentIDs, std::vector);
  vtkMRMLPrintStringMacro(BodySegmentID);
  vtkMRMLPrintStringMacro(DoseEngineName);
  vtkMRMLPrintStringMacro(PlanOptimizerName);
  vtkMRMLPrintStringMacro(LeafSequencerName);
  vtkMRMLPrintFloatMacro(RxDose);
  vtkMRMLPrintIntMacro(IsocenterSpecification);
  vtkMRMLPrintVectorMacro(DoseGridSpacing, double, 3);
  vtkMRMLPrintBooleanMacro(IonPlanFlag);
  vtkMRMLPrintStdStringMacro(RadiationMode);
  vtkMRMLPrintIntMacro(NumberOfFractions);

  // Beams
  std::vector<vtkMRMLRTBeamNode*> beams;
  this->GetBeams(beams);
  for (std::vector<vtkMRMLRTBeamNode*>::iterator beamIt = beams.begin(); beamIt != beams.end(); ++beamIt)
  {
    vtkMRMLRTBeamNode* beamNode = (*beamIt);
    beamNode->PrintSelf(os, indent.GetNextIndent());
  }

  vtkMRMLPrintEndMacro();
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetDoseEngineName(const char* engineName)
{
  vtkDebugMacro(<< this->GetClassName() << " (" << this << "): setting DoseEngineName to " << (engineName ? engineName : "(null)"));
  if (this->DoseEngineName == nullptr && engineName == nullptr) { return;}
  if (this->DoseEngineName && engineName && (!strcmp(this->DoseEngineName,engineName))) { return;}

  // Set dose engine name
  delete [] this->DoseEngineName;
  if (engineName)
  {
    size_t n = strlen(engineName) + 1;
    this->DoseEngineName = new char[n];
    strcpy(this->DoseEngineName, engineName);
  }
  else
  {
    this->DoseEngineName = nullptr;
  }

  // Invoke events
  this->Modified();
  this->InvokeEvent(vtkMRMLRTPlanNode::DoseEngineChanged, this);
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetPlanOptimizerName(const char* optimizerName)
{
  vtkDebugMacro(<< this->GetClassName() << " (" << this << "): setting PlanOptimizerName to " << (optimizerName ? optimizerName : "(null)"));
  if (this->PlanOptimizerName == nullptr && optimizerName == nullptr) { return; }
  if (this->PlanOptimizerName && optimizerName && (!strcmp(this->PlanOptimizerName, optimizerName))) { return; }

  // Set plan optimizer name
  delete[] this->PlanOptimizerName;
  if (optimizerName)
  {
    size_t n = strlen(optimizerName) + 1;
    this->PlanOptimizerName = new char[n];
    strcpy(this->PlanOptimizerName, optimizerName);
  }
  else
  {
    this->PlanOptimizerName = nullptr;
  }

  // Invoke events
  this->Modified();
  this->InvokeEvent(vtkMRMLRTPlanNode::PlanOptimizerChanged, this);
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::ProcessMRMLEvents(vtkObject *caller, unsigned long eventID, void *callData)
{
  Superclass::ProcessMRMLEvents(caller, eventID, callData);

  if (!this->Scene)
  {
    return;
  }
  if (this->Scene->IsBatchProcessing())
  {
    return;
  }

  if (eventID == vtkMRMLMarkupsNode::PointModifiedEvent
    && caller == this->GetPoisMarkupsFiducialNode())
  {
    // Update the model
    this->InvokeCustomModifiedEvent(vtkMRMLRTPlanNode::IsocenterModifiedEvent);
  }
}

//----------------------------------------------------------------------------
vtkMRMLScalarVolumeNode* vtkMRMLRTPlanNode::GetReferenceVolumeNode()
{
  return vtkMRMLScalarVolumeNode::SafeDownCast(this->GetNodeReference(REFERENCE_VOLUME_REFERENCE_ROLE));
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetAndObserveReferenceVolumeNode(vtkMRMLScalarVolumeNode* node)
{
  if (node && this->Scene != node->GetScene())
    {
    vtkErrorMacro("Cannot set reference: the referenced and referencing node are not in the same scene");
    return;
    }

  this->SetNodeReferenceID(REFERENCE_VOLUME_REFERENCE_ROLE, (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
vtkMRMLSegmentationNode* vtkMRMLRTPlanNode::GetSegmentationNode()
{
  return vtkMRMLSegmentationNode::SafeDownCast(this->GetNodeReference(SEGMENTATION_REFERENCE_ROLE));
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetAndObserveSegmentationNode(vtkMRMLSegmentationNode* node)
{
  if (node && this->Scene != node->GetScene())
    {
    vtkErrorMacro("Cannot set reference: the referenced and referencing node are not in the same scene");
    return;
    }

  this->SetNodeReferenceID(SEGMENTATION_REFERENCE_ROLE, (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
vtkMRMLMarkupsFiducialNode* vtkMRMLRTPlanNode::GetPoisMarkupsFiducialNode()
{
  return vtkMRMLMarkupsFiducialNode::SafeDownCast(this->GetNodeReference(POIS_MARKUPS_REFERENCE_ROLE));
}

//----------------------------------------------------------------------------
vtkMRMLMarkupsFiducialNode* vtkMRMLRTPlanNode::CreatePoisMarkupsFiducialNode()
{
  vtkMRMLMarkupsFiducialNode* markupsNode = vtkMRMLMarkupsFiducialNode::SafeDownCast(this->GetNodeReference(POIS_MARKUPS_REFERENCE_ROLE));
  if (!markupsNode)
  {
    markupsNode = this->CreateMarkupsFiducialNode();
  }

  if (!markupsNode)
  {
    vtkErrorMacro("GetPoisMarkupsFiducialNode: Could not create Markups node for RTPlan");
  }
  else
  {
    this->IsPoisMarkupsFiducialNodeValid();
  }

  return markupsNode;
}

//----------------------------------------------------------------------------
bool vtkMRMLRTPlanNode::IsPoisMarkupsFiducialNodeValid()
{
  vtkMRMLMarkupsFiducialNode* markupsNode = vtkMRMLMarkupsFiducialNode::SafeDownCast(this->GetNodeReference(POIS_MARKUPS_REFERENCE_ROLE));
  if (!markupsNode)
  {
    return false;
  }

  // Check if markups node contains default fiducials
  if (markupsNode->GetNthControlPointLabel(ISOCENTER_FIDUCIAL_INDEX) != std::string(ISOCENTER_FIDUCIAL_NAME))
  {
    vtkErrorMacro("IsPoisMarkupsFiducialNodeValid: Unable to access isocenter fiducial in the markups node belonging to plan " << this->Name);
    return false;
  }

  return true;
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetAndObservePoisMarkupsFiducialNode(vtkMRMLMarkupsFiducialNode* node)
{
  if (node && this->Scene != node->GetScene())
    {
    vtkErrorMacro("Cannot set reference: the referenced and referencing node are not in the same scene");
    return;
    }

  this->SetNodeReferenceID(POIS_MARKUPS_REFERENCE_ROLE, (node ? node->GetID() : nullptr));

  if (node)
  {
    vtkNew<vtkIntArray> events;
    events->InsertNextValue(vtkMRMLMarkupsNode::PointModifiedEvent);
    vtkObserveMRMLObjectEventsMacro(node, events);

    this->IsPoisMarkupsFiducialNodeValid();
  }
}

//----------------------------------------------------------------------------
vtkMRMLMarkupsFiducialNode* vtkMRMLRTPlanNode::CreateMarkupsFiducialNode()
{
  if (!this->GetScene())
  {
    vtkErrorMacro("CreateMarkupsFiducialNode: Invalid MRML scene");
    return nullptr;
  }

  // Create name
  std::string markupsName = std::string(this->GetName()) + "_POI";

  // Create markups node (subject hierarchy node is created automatically)
  vtkNew<vtkMRMLMarkupsFiducialNode> markupsNode;
  markupsNode->SetName(markupsName.c_str());

  // Populate POI markups with default fiducials
  vtkVector3d pointCoord(0,0,0);
  markupsNode->AddControlPoint( pointCoord, ISOCENTER_FIDUCIAL_NAME); // index 0: ISOCENTER_FIDUCIAL_INDEX

  // Lock isocenter fiducial based on isocenter specification setting
  if (this->IsocenterSpecification == vtkMRMLRTPlanNode::CenterOfTarget)
  {
    markupsNode->SetNthControlPointLocked(ISOCENTER_FIDUCIAL_INDEX, true);
  }

  this->GetScene()->AddNode(markupsNode);
  this->SetAndObservePoisMarkupsFiducialNode(markupsNode);

  // If plan belongs to a study, set the markups node as belonging to the same study
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->GetScene());
  if (!shNode)
  {
    vtkErrorMacro("CreateMarkupsFiducialNode: Failed to access subject hierarchy node");
    return markupsNode.GetPointer();
  }
  vtkIdType planShItemID = this->GetPlanSubjectHierarchyItemID();
  if (!planShItemID)
  {
    vtkErrorMacro("CreateMarkupsFiducialNode: Subject hierarchy item should always exist for RTPlan");
    return markupsNode.GetPointer();
  }
  shNode->CreateItem(planShItemID, markupsNode);

  return markupsNode.GetPointer();
}

//----------------------------------------------------------------------------
bool vtkMRMLRTPlanNode::GetIsocenterPosition(double isocenter[3])
{
  vtkMRMLMarkupsFiducialNode* fiducialNode = this->CreatePoisMarkupsFiducialNode();
  if (!fiducialNode)
  {
    vtkErrorMacro("GetIsocenterPosition: Unable to access fiducial node for plan " << this->Name);
    return false;
  }

  fiducialNode->GetNthControlPointPosition(ISOCENTER_FIDUCIAL_INDEX, isocenter);
  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLRTPlanNode::SetIsocenterPosition(double isocenter[3])
{
  vtkMRMLMarkupsFiducialNode* fiducialNode = this->CreatePoisMarkupsFiducialNode();
  if (!fiducialNode)
  {
    vtkErrorMacro("SetIsocenterPosition: Unable to access fiducial node for plan " << this->Name);
    return false;
  }

  fiducialNode->SetNthControlPointPosition(ISOCENTER_FIDUCIAL_INDEX, isocenter);

  return true;
}

//----------------------------------------------------------------------------
std::vector<std::string> vtkMRMLRTPlanNode::GetTargetSegmentIDs()
{
  return this->TargetSegmentIDs;
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetTargetSegmentIDs(std::vector<std::string> targetSegmentIDs)
{
  this->TargetSegmentIDs = targetSegmentIDs;
}

//----------------------------------------------------------------------------
vtkMRMLScalarVolumeNode* vtkMRMLRTPlanNode::GetOutputTotalDoseVolumeNode()
{
  return vtkMRMLScalarVolumeNode::SafeDownCast(this->GetNodeReference(OUTPUT_TOTAL_DOSE_VOLUME_REFERENCE_ROLE));
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetAndObserveOutputTotalDoseVolumeNode(vtkMRMLScalarVolumeNode* node)
{
  if (node && this->Scene != node->GetScene())
    {
    vtkErrorMacro("Cannot set reference: the referenced and referencing node are not in the same scene");
    return;
    }

  this->SetNodeReferenceID(OUTPUT_TOTAL_DOSE_VOLUME_REFERENCE_ROLE, (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
vtkMRMLTableNode* vtkMRMLRTPlanNode::GetDoseReferenceTableNode()
{
  return vtkMRMLTableNode::SafeDownCast(this->GetNodeReference(DOSE_REFERENCE_TABLE_ROLE));
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetAndObserveDoseReferenceTableNode(vtkMRMLTableNode* node)
{
  if (node && this->Scene != node->GetScene())
    {
    vtkErrorMacro("Cannot set reference: the referenced and referencing node are not in the same scene");
    return;
    }

  this->SetNodeReferenceID(DOSE_REFERENCE_TABLE_ROLE, (node ? node->GetID() : nullptr));
}

//---------------------------------------------------------------------------
void vtkMRMLRTPlanNode::GetBeams(vtkCollection *beams)
{
  if (!beams)
  {
    vtkErrorMacro("GetBeams: Invalid input beam collection");
    return;
  }
  beams->RemoveAllItems();

  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->GetScene());
  if (!shNode)
  {
    vtkErrorMacro("GetBeams: Failed to access subject hierarchy node");
    return;
  }

  vtkIdType planShItemID = this->GetPlanSubjectHierarchyItemID();
  if (planShItemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
  {
    vtkErrorMacro("GetBeams: Failed to access RT plan subject hierarchy item, although it should always be available");
    return;
  }

  shNode->GetDataNodesInBranch(planShItemID, beams, "vtkMRMLRTBeamNode");
}

//---------------------------------------------------------------------------
void vtkMRMLRTPlanNode::GetBeams(std::vector<vtkMRMLRTBeamNode*>& beams)
{
  beams.clear();

  // Get unsorted list from hierarchy
  vtkNew<vtkCollection> beamCollection;
  this->GetBeams(beamCollection);

  // Insertion sort puts them into vector sorted by beam number
  beamCollection->InitTraversal();
  for (int i=0; i<beamCollection->GetNumberOfItems(); ++i)
  {
    vtkMRMLRTBeamNode* beamNode = vtkMRMLRTBeamNode::SafeDownCast(beamCollection->GetItemAsObject(i));
    int newBeamNumber = beamNode->GetBeamNumber();
    std::vector<vtkMRMLRTBeamNode*>::iterator it = beams.begin();
    while (it != beams.end())
    {
      int thisBeamNumber = (*it)->GetBeamNumber();
      if (thisBeamNumber > newBeamNumber)
      {
        break;
      }
      ++it;
    }
    beams.insert(it, beamNode);
  }
}

//---------------------------------------------------------------------------
int vtkMRMLRTPlanNode::GetNumberOfBeams()
{
  vtkNew<vtkCollection> beamCollection;
  this->GetBeams(beamCollection);
  return beamCollection->GetNumberOfItems();
}

//---------------------------------------------------------------------------
vtkMRMLRTBeamNode* vtkMRMLRTPlanNode::GetBeamByName(const std::string& beamName)
{
  vtkIdType planShItemID = this->GetPlanSubjectHierarchyItemID();
  if (planShItemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
  {
    vtkErrorMacro("GetBeamByName: Failed to access RT plan subject hierarchy item, although it should always be available");
    return nullptr;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->GetScene());
  if (!shNode)
  {
    vtkErrorMacro("GetBeamByName: Failed to access subject hierarchy node");
    return nullptr;
  }

  vtkNew<vtkCollection> beamCollection;
  shNode->GetDataNodesInBranch(planShItemID, beamCollection, "vtkMRMLRTBeamNode");

  beamCollection->InitTraversal();
  for (int i=0; i<beamCollection->GetNumberOfItems(); ++i)
  {
    vtkMRMLRTBeamNode* beamNode = vtkMRMLRTBeamNode::SafeDownCast(beamCollection->GetItemAsObject(i));
    if (beamNode && beamNode->GetName()
      && !strcmp(beamNode->GetName(), beamName.c_str()))
    {
      return beamNode;
    }
  }
  return nullptr;
}

//---------------------------------------------------------------------------
vtkMRMLRTBeamNode* vtkMRMLRTPlanNode::GetBeamByNumber(int beamNumber)
{
  vtkIdType planShItemID = this->GetPlanSubjectHierarchyItemID();
  if (planShItemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
  {
    vtkErrorMacro("GetBeamByName: Failed to access RT plan subject hierarchy item, although it should always be available");
    return nullptr;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->GetScene());
  if (!shNode)
  {
    vtkErrorMacro("GetBeamByName: Failed to access subject hierarchy node");
    return nullptr;
  }

  vtkNew<vtkCollection> beamCollection;
  shNode->GetDataNodesInBranch(planShItemID, beamCollection, "vtkMRMLRTBeamNode");

  beamCollection->InitTraversal();
  for (int i=0; i<beamCollection->GetNumberOfItems(); ++i)
  {
    vtkMRMLRTBeamNode* beamNode = vtkMRMLRTBeamNode::SafeDownCast(beamCollection->GetItemAsObject(i));
    if (beamNode && beamNode->GetBeamNumber() == beamNumber)
    {
      return beamNode;
    }
  }
  return nullptr;
}

//---------------------------------------------------------------------------
std::string vtkMRMLRTPlanNode::GenerateNewBeamName()
{
  std::stringstream newBeamNameStream;
  newBeamNameStream << vtkMRMLRTBeamNode::NEW_BEAM_NODE_NAME_PREFIX << this->NextBeamNumber;
  return newBeamNameStream.str();
}

//---------------------------------------------------------------------------
void vtkMRMLRTPlanNode::AddBeam(vtkMRMLRTBeamNode* beamNode)
{
  if (!this->GetScene())
  {
    vtkErrorMacro("AddBeam: Invalid MRML scene");
    return;
  }
  if (!beamNode)
  {
    return;
  }

  // Get subject hierarchy item for the RT Plan
  vtkIdType planShItemID = this->GetPlanSubjectHierarchyItemID();
  if (planShItemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
  {
    vtkErrorMacro("AddBeam: Failed to access RT plan subject hierarchy item, although it should always be available");
    return;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(beamNode->GetScene());
  if (!shNode)
  {
    vtkErrorMacro("AddBeam: Failed to access subject hierarchy node");
    return;
  }

  // Set the beam number
  beamNode->SetBeamNumber(this->NextBeamNumber++);

  // Add beam node in the right subject hierarchy branch
  shNode->CreateItem(planShItemID, beamNode);

  // Invoke beam added event (logic will create beam geometry and transform node)
  this->InvokeEvent(vtkMRMLRTPlanNode::BeamAdded, (void*)beamNode->GetID());
  this->Modified();
}

//---------------------------------------------------------------------------
void vtkMRMLRTPlanNode::AddProxyBeam(vtkMRMLRTBeamNode* beamNode)
{
  if (!this->GetScene())
  {
    vtkErrorMacro("AddProxyBeam: Invalid MRML scene");
    return;
  }
  if (!beamNode)
  {
    return;
  }

  // Get subject hierarchy item for the RT Plan
  vtkIdType planShItemID = this->GetPlanSubjectHierarchyItemID();
  if (planShItemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
  {
    vtkErrorMacro("AddProxyBeam: Failed to access RT plan subject hierarchy item, although it should always be available");
    return;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(beamNode->GetScene());
  if (!shNode)
  {
    vtkErrorMacro("AddProxyBeam: Failed to access subject hierarchy node");
    return;
  }

  // Set the beam number
  beamNode->SetBeamNumber(this->NextBeamNumber++);

  // Add beam node in the right subject hierarchy branch
  shNode->CreateItem(planShItemID, beamNode);
  this->Modified();
}

//---------------------------------------------------------------------------
void vtkMRMLRTPlanNode::RemoveBeam(vtkMRMLRTBeamNode* beamNode)
{
  if (!this->GetScene())
  {
    vtkErrorMacro("RemoveBeam: Invalid MRML scene");
    return;
  }

  // Fire beam added event (do it first so that operations can be performed with beam while exists)
  this->InvokeEvent(vtkMRMLRTPlanNode::BeamRemoved, (void*)beamNode->GetID());

  // Discard the animation this beam belongs to, if any, before the beam itself goes away
  this->RemoveSequencesForBeam(beamNode);

  // Remove range shifter node exclusively owned by an ion beam. Otherwise it is left behind in the
  // scene with no parent beam, which breaks 3D view auto-centering.
  vtkMRMLRTIonBeamNode* ionBeamNode = vtkMRMLRTIonBeamNode::SafeDownCast(beamNode);
  if (ionBeamNode)
  {
    vtkMRMLRTIonRangeShifterNode* rangeShifterNode = ionBeamNode->GetRangeShifterNode();
    if (rangeShifterNode && this->GetScene()->IsNodePresent(rangeShifterNode))
    {
      this->GetScene()->RemoveNode(rangeShifterNode);
    }
  }

  // Remove beam node from the scene. The subject hierarchy item will automatically be removed
  this->GetScene()->RemoveNode(beamNode);

  this->Modified();
}

//---------------------------------------------------------------------------
void vtkMRMLRTPlanNode::RemoveSequencesForBeam(vtkMRMLRTBeamNode* beamNode)
{
  vtkMRMLScene* scene = this->GetScene();
  if (!scene || !beamNode || !beamNode->GetID())
  {
    return;
  }

  // A beam loaded from a DICOM dynamic beam sequence is the proxy node of a sequence browser, which
  // also drives the beam transform, the leaf position or scan spot table, and the range shifter.
  // Removing only the beam leaves the browser behind, and the sequences module then re-creates the
  // missing proxy at the top level of the scene, outside of any plan, so the beam appears to come
  // back from the dead as a stray item. Take the whole animation with it instead
  std::vector<vtkMRMLNode*> candidateBrowserNodes;
  scene->GetNodesByClass("vtkMRMLSequenceBrowserNode", candidateBrowserNodes);

  vtkSmartPointer<vtkMRMLSequenceBrowserNode> browserNode;
  for (vtkMRMLNode* node : candidateBrowserNodes)
  {
    vtkMRMLSequenceBrowserNode* currentBrowserNode = vtkMRMLSequenceBrowserNode::SafeDownCast(node);
    if (currentBrowserNode && currentBrowserNode->IsProxyNodeID(beamNode->GetID()))
    {
      browserNode = currentBrowserNode;
      break;
    }
  }
  if (!browserNode)
  {
    // Static beam, nothing else to clean up
    return;
  }

  std::vector<vtkMRMLNode*> proxyNodes;
  browserNode->GetAllProxyNodes(proxyNodes);
  std::vector<vtkMRMLSequenceNode*> sequenceNodes;
  browserNode->GetSynchronizedSequenceNodes(sequenceNodes, true);

  // Remove the browser first so that it cannot restore any proxy while the rest is being removed
  scene->RemoveNode(browserNode);

  for (vtkMRMLSequenceNode* sequenceNode : sequenceNodes)
  {
    if (sequenceNode)
    {
      scene->RemoveNode(sequenceNode);
    }
  }

  // The remaining proxies belong to the beam and are meaningless without it. The beam itself is left
  // for the caller to remove, so that the events it still needs to fire happen in the right order.
  for (vtkMRMLNode* proxyNode : proxyNodes)
  {
    if (proxyNode && proxyNode != beamNode)
    {
      scene->RemoveNode(proxyNode);
    }
  }
}

//---------------------------------------------------------------------------
void vtkMRMLRTPlanNode::RemoveAllBeams()
{
  this->DisableModifiedEventOn();

  std::vector<vtkMRMLRTBeamNode*> beams;
  this->GetBeams(beams);
  for (std::vector<vtkMRMLRTBeamNode*>::iterator beamIt = beams.begin(); beamIt != beams.end(); ++beamIt)
  {
    vtkMRMLRTBeamNode* beamNode = (*beamIt);
    this->RemoveBeam(beamNode);
  }

  this->DisableModifiedEventOff();
  this->InvokePendingModifiedEvent();
}

//---------------------------------------------------------------------------
vtkIdType vtkMRMLRTPlanNode::GetPlanSubjectHierarchyItemID()
{
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(this->GetScene());
  if (!shNode)
  {
    vtkErrorMacro("GetPlanSubjectHierarchyItemID: Failed to access subject hierarchy node");
    return vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID;
  }

  vtkIdType planShItemID = shNode->GetItemByDataNode(this);

  // If none found, create new subject hierarchy item for the RT Plan
  if (planShItemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID && this->GetScene())
  {
    planShItemID = shNode->CreateItem(shNode->GetSceneItemID(), this);
  }
  if (planShItemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
  {
    vtkErrorMacro("GetPlanSubjectHierarchyItemID: Could not create subject hierarchy item");
  }

  return planShItemID;
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetIsocenterSpecification(vtkMRMLRTPlanNode::IsocenterSpecificationType isoSpec)
{
  if (isoSpec == this->GetIsocenterSpecification())
  {
    return;
  }

  // Get POIs markups node
  vtkMRMLMarkupsFiducialNode* fiducialNode = this->CreatePoisMarkupsFiducialNode();
  if (!fiducialNode)
  {
    vtkErrorMacro("SetIsocenterSpecification: Unable to access fiducial node for plan " << this->Name);
    return;
  }

  this->IsocenterSpecification = isoSpec;

  // Move isocenter to center of target if specified (and not disabled by the second parameter)
  if (isoSpec == vtkMRMLRTPlanNode::CenterOfTarget)
  {
    // Calculate target center and move isocenter to that point
    this->SetIsocenterToTargetCenter();

    // Lock isocenter fiducial so that user cannot move it
    fiducialNode->SetNthControlPointLocked(ISOCENTER_FIDUCIAL_INDEX, true);
  }
  else // ArbitraryPoint
  {
    // Unlock isocenter fiducial so that user can move it
    fiducialNode->SetNthControlPointLocked(ISOCENTER_FIDUCIAL_INDEX, false);
  }

  this->Modified();
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetIsocenterSpecification(int isocenterSpec)
{
  switch (isocenterSpec)
  {
    case 0:
      SetIsocenterSpecification(IsocenterSpecificationType::CenterOfTarget);
      break;
    default:
      SetIsocenterSpecification(IsocenterSpecificationType::ArbitraryPoint);
      break;
  }
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetIsocenterToTargetCenter()
{
  if (this->TargetSegmentIDs.empty())
  {
    vtkErrorMacro("SetIsocenterToTargetCenter: Unable to set isocenter to target segment as no target segment defined in beam " << this->Name);
    return;
  }

  // Compute center of target segment
  double center[3] = {0.0,0.0,0.0};
  if (!this->ComputeTargetVolumeCenter(center))
  {
    vtkErrorMacro("SetIsocenterToTargetCenter: Failed to compute target volume center");
    return;
  }

  // Set isocenter in parent plan
  if (!this->SetIsocenterPosition(center))
  {
    vtkErrorMacro("SetIsocenterToTargetCenter: Failed to set plan isocenter");
    return;
  }
}

//----------------------------------------------------------------------------
vtkSmartPointer<vtkPolyData> vtkMRMLRTPlanNode::GetTargetClosedSurface()
{
  vtkMRMLSegmentationNode* segmentationNode = this->GetSegmentationNode();
  std::vector<std::string> targetSegmentIDs = this->TargetSegmentIDs;

  // Return closed surface of the single target segment if only one segment specified
  if (targetSegmentIDs.size() == 1)
  {
    return segmentationNode->GetClosedSurfaceInternalRepresentation(
      targetSegmentIDs[0]);
  }

  // Get merged labelmap
  vtkSmartPointer<vtkOrientedImageData> mergedLabelmap = this->GetTargetOrientedImageData();

  // Import as temporary segment
  std::string tempSegmentID = "TempMergedTarget";
  vtkSlicerSegmentationsModuleLogic::ImportLabelmapToSegmentationNode(
    mergedLabelmap, segmentationNode, tempSegmentID.c_str());

  // Get closed surface
  vtkPolyData* surface = segmentationNode->GetClosedSurfaceInternalRepresentation(tempSegmentID);

  // Clean up
  segmentationNode->GetSegmentation()->RemoveSegment(tempSegmentID);

  return surface;
}

//----------------------------------------------------------------------------
vtkSmartPointer<vtkOrientedImageData> vtkMRMLRTPlanNode::GetTargetOrientedImageData()
{
  vtkMRMLSegmentationNode* segmentationNode = this->GetSegmentationNode();
  if (!segmentationNode)
  {
    vtkErrorMacro("GetMergedTargetOrientedImageData: Failed to get segmentation node");
    return nullptr;
  }

  std::vector<std::string> targetSegmentIDs = this->TargetSegmentIDs;

  if (targetSegmentIDs.empty())
  {
    vtkErrorMacro("GetMergedTargetOrientedImageData: No target segments specified");
    return nullptr;
  }

  // Return labelmap of the single target segment if only one segment specified (no need to merge)
  if (targetSegmentIDs.size() == 1)
  {
    return this->GetSingleTargetOrientedImageData(targetSegmentIDs[0]);
  }

  // Get segment IDs as string array
  vtkSmartPointer<vtkStringArray> segmentIDs = vtkSmartPointer<vtkStringArray>::New();
  for (const std::string id : targetSegmentIDs)
  {
    if (!id.empty())
    {
      segmentIDs->InsertNextValue(id);
    }
  }
  // Make sure binary labelmap representation exists
  if (!segmentationNode->GetSegmentation()->ContainsRepresentation(
    vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName()))
  {
    segmentationNode->GetSegmentation()->CreateRepresentation(
      vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName());
  }

  // Merge segments into one labelmap
  vtkSmartPointer<vtkOrientedImageData> mergedLabelmap = vtkSmartPointer<vtkOrientedImageData>::New();
  vtkSlicerSegmentationsModuleLogic::GenerateMergedLabelmapInReferenceGeometry(
    segmentationNode,
    this->GetReferenceVolumeNode(),
    segmentIDs,
    vtkSegmentation::EXTENT_UNION_OF_EFFECTIVE_SEGMENTS,
    mergedLabelmap);

  return mergedLabelmap;
}

//----------------------------------------------------------------------------
vtkSmartPointer<vtkOrientedImageData> vtkMRMLRTPlanNode::GetSingleTargetOrientedImageData(const std::string& segmentID)
{
  vtkSmartPointer<vtkOrientedImageData> targetOrientedImageData;
  vtkMRMLSegmentationNode* segmentationNode = this->GetSegmentationNode();
  if (!segmentationNode)
  {
    vtkErrorMacro("GetTargetOrientedImageData: Failed to get target segmentation node");
    return targetOrientedImageData;
  }

  vtkSegmentation* segmentation = segmentationNode->GetSegmentation();
  if (!segmentation)
  {
    vtkErrorMacro("GetTargetOrientedImageData: Failed to get segmentation");
    return targetOrientedImageData;
  }

  if (this->TargetSegmentIDs.empty())
  {
    vtkErrorMacro("GetTargetOrientedImageData: No target segment specified");
    return targetOrientedImageData;
  }
  vtkSegment* segment = segmentation->GetSegment(segmentID);
  if (!segment)
  {
    vtkErrorMacro("GetTargetOrientedImageData: Failed to get segment");
    return targetOrientedImageData;
  }

  if (segmentation->ContainsRepresentation(vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName()))
  {
#if Slicer_VERSION_MAJOR >= 5 || (Slicer_VERSION_MAJOR >= 4 && Slicer_VERSION_MINOR >= 11)
    segmentationNode->GetBinaryLabelmapRepresentation(segmentID, targetOrientedImageData);
#else
    targetOrientedImageData = vtkSmartPointer<vtkOrientedImageData>::New();
    targetOrientedImageData->DeepCopy(vtkOrientedImageData::SafeDownCast(
        segment->GetRepresentation(vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName())));
#endif
  }
  else
  {
    // Need to convert
    targetOrientedImageData = vtkSmartPointer<vtkOrientedImageData>::Take(vtkOrientedImageData::SafeDownCast(
      vtkSlicerSegmentationsModuleLogic::CreateRepresentationForOneSegment(
        segmentation, segmentID, vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName())));
    if (!targetOrientedImageData.GetPointer())
    {
      std::string errorMessage("Failed to convert target segment into binary labelmap");
      vtkErrorMacro("GetTargetOrientedImageData: " << errorMessage);
      return targetOrientedImageData;
    }
  }

  // Apply parent transformation nodes if necessary
  if (!vtkSlicerSegmentationsModuleLogic::ApplyParentTransformToOrientedImageData(segmentationNode, targetOrientedImageData))
  {
    std::string errorMessage("Failed to apply parent transformation to target segment");
    vtkErrorMacro("GetTargetOrientedImageData: " << errorMessage);
    return targetOrientedImageData;
  }
  return targetOrientedImageData;
}

//----------------------------------------------------------------------------
bool vtkMRMLRTPlanNode::ComputeTargetVolumeCenter(double center[3])
{
  //TODO: currently only mean of segment centers is computed,
  //but it would be more accurate to compute center of mass of the combined target volume.
  center[0] = center[1] = center[2] = 0.0;

  if (!this->Scene)
  {
    vtkErrorMacro("ComputeTargetVolumeCenter: Invalid MRML scene");
    return false;
  }
  vtkMRMLSegmentationNode* segmentationNode = this->GetSegmentationNode();
  if (!segmentationNode)
  {
    vtkErrorMacro("ComputeTargetVolumeCenter: Failed to get target segmentation node");
    return false;
  }
  if (this->TargetSegmentIDs.empty())
  {
    vtkErrorMacro("ComputeTargetVolumeCenter: No target segments specified");
    return false;
  }

  std::vector<std::string> targetSegmentIDs = this->TargetSegmentIDs;

  int count = 0;
  for (std::string segmentID : targetSegmentIDs)
  {
    double* centerRas = segmentationNode->GetSegmentCenterRAS(segmentID);
    if (!centerRas)
    {
      vtkErrorMacro("ComputeTargetVolumeCenter: Failed to get center of segment with ID " << segmentID);
      return false;
    }
    center[0] += centerRas[0];
    center[1] += centerRas[1];
    center[2] += centerRas[2];
    count++;
  }
  if (count > 0)
  {
    center[0] /= count;
    center[1] /= count;
    center[2] /= count;
    return true;
  }
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetDoseGridSpacingComponent(int index, double value)
{
  if (index < 0 || index > 2)
  {
    vtkErrorMacro("SetDoseGridSpacingComponent: Invalid index");
    return;
  }

  this->DoseGridSpacing[index] = value;
  this->Modified();
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetDoseGridSpacingToCTGridSpacing()
{
  vtkMRMLScalarVolumeNode* referenceVolumeNode = this->GetReferenceVolumeNode();
  if (!referenceVolumeNode)
  {
    vtkErrorMacro("SetDoseGridSpacingToCTGridDim: Invalid reference volume node");
    return;
  }

  double spacing[3] = { 0.0, 0.0, 0.0 };
  referenceVolumeNode->GetSpacing(spacing);

  this->SetDoseGridSpacingComponent(0, spacing[0]);
  this->SetDoseGridSpacingComponent(1, spacing[1]);
  this->SetDoseGridSpacingComponent(2, spacing[2]);
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetInversePlanFlag(bool InversePlanFlag)
{
  this->InversePlanFlag = InversePlanFlag;

  // Invoke events
  this->Modified();
  this->InvokeEvent(vtkMRMLRTPlanNode::InversePlanFlagChanged, this);
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetIonPlanFlag(bool ionPlanFlag)
{
  if (this->IonPlanFlag != ionPlanFlag)
  {
    // Ion beams and conventional beams cannot be converted into one another
    if (this->HasBeams())
    {
      vtkErrorMacro("SetIonPlanFlag: Cannot change between an ion and a non-ion plan while the plan has beams. "
        "Remove the beams first.");
      return;
    }
    this->IonPlanFlag = ionPlanFlag;
    this->Modified();
  }
  // Keep the radiation mode consistent with the flag
  if (vtkMRMLRTPlanNode::IsIonRadiationMode(this->RadiationMode) != ionPlanFlag)
  {
    this->SetRadiationMode(ionPlanFlag ? "protons" : "photons");
  }
}

//----------------------------------------------------------------------------
void vtkMRMLRTPlanNode::SetRadiationMode(const std::string& radiationMode)
{
  if (!vtkMRMLRTPlanNode::IsIonRadiationMode(radiationMode) && !vtkMRMLRTPlanNode::IsNonIonRadiationMode(radiationMode))
  {
    vtkErrorMacro("SetRadiationMode: Unknown radiation mode '" << radiationMode << "'. The radiation mode is not changed.");
    return;
  }
  if (this->RadiationMode == radiationMode)
  {
    return;
  }
  if (vtkMRMLRTPlanNode::IsIonRadiationMode(radiationMode) != this->IonPlanFlag && this->HasBeams())
  {
    vtkErrorMacro("SetRadiationMode: Cannot change between an ion and a non-ion radiation mode while the plan has beams. "
      "Remove the beams first.");
    return;
  }
  this->RadiationMode = radiationMode;
  this->Modified();
  this->SetIonPlanFlag(vtkMRMLRTPlanNode::IsIonRadiationMode(radiationMode));
}

//----------------------------------------------------------------------------
bool vtkMRMLRTPlanNode::HasBeams()
{
  vtkMRMLScene* scene = this->GetScene();
  if (!scene || scene->IsImporting())
  {
    return false;
  }
  vtkMRMLSubjectHierarchyNode* shNode = vtkMRMLSubjectHierarchyNode::GetSubjectHierarchyNode(scene);
  vtkIdType planShItemID = shNode ? shNode->GetItemByDataNode(this) : vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID;
  if (planShItemID == vtkMRMLSubjectHierarchyNode::INVALID_ITEM_ID)
  {
    return false;
  }
  vtkNew<vtkCollection> beams;
  shNode->GetDataNodesInBranch(planShItemID, beams, "vtkMRMLRTBeamNode");
  return beams->GetNumberOfItems() > 0;
}

//----------------------------------------------------------------------------
bool vtkMRMLRTPlanNode::IsIonRadiationMode(const std::string& radiationMode)
{
  return radiationMode == "protons" || radiationMode == "helium" || radiationMode == "carbon" || radiationMode == "oxygen";
}

//----------------------------------------------------------------------------
bool vtkMRMLRTPlanNode::IsNonIonRadiationMode(const std::string& radiationMode)
{
  return radiationMode == "photons" || radiationMode == "electrons" || radiationMode == "VHEE"
    || radiationMode == "positrons" || radiationMode == "neutrons";
}

//----------------------------------------------------------------------------
std::string vtkMRMLRTPlanNode::GetRadiationModeDisplayName(const std::string& radiationMode)
{
  if (radiationMode == "photons") { return vtkMRMLTr("vtkMRMLRTPlanNode", "Photons"); }
  if (radiationMode == "electrons") { return vtkMRMLTr("vtkMRMLRTPlanNode", "Electrons"); }
  if (radiationMode == "VHEE") { return vtkMRMLTr("vtkMRMLRTPlanNode", "VHEE"); }
  if (radiationMode == "positrons") { return vtkMRMLTr("vtkMRMLRTPlanNode", "Positrons"); }
  if (radiationMode == "neutrons") { return vtkMRMLTr("vtkMRMLRTPlanNode", "Neutrons"); }
  if (radiationMode == "protons") { return vtkMRMLTr("vtkMRMLRTPlanNode", "Protons"); }
  if (radiationMode == "helium") { return vtkMRMLTr("vtkMRMLRTPlanNode", "Helium ions"); }
  if (radiationMode == "carbon") { return vtkMRMLTr("vtkMRMLRTPlanNode", "Carbon ions"); }
  if (radiationMode == "oxygen") { return vtkMRMLTr("vtkMRMLRTPlanNode", "Oxygen ions"); }
  return radiationMode;
}
