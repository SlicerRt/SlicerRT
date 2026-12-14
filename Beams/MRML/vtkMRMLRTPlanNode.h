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

#ifndef __vtkMRMLRTPlanNode_h
#define __vtkMRMLRTPlanNode_h

// Beams includes
#include "vtkSlicerBeamsModuleMRMLExport.h"

// MRML includes
#include <vtkMRMLFolderDisplayNode.h>
#include <vtkMRMLScene.h>

// SegmentationCore includes
#include "vtkOrientedImageData.h"
#include <vtkSmartPointer.h>

class vtkCollection;
class vtkMRMLMarkupsFiducialNode;
class vtkMRMLRTBeamNode;
class vtkMRMLScalarVolumeNode;
class vtkMRMLSegmentationNode;
class vtkMRMLTableNode;

/// \ingroup SlicerRt_QtModules_Beams
/// \brief Base class of folder display node, so that it behaves as folder in Subject Hierarchy
class VTK_SLICER_BEAMS_MODULE_MRML_EXPORT vtkMRMLRTPlanNode : public vtkMRMLFolderDisplayNode
{
public:
  enum IsocenterSpecificationType
  {
    CenterOfTarget = 0,
    ArbitraryPoint
  };

  static const char* ISOCENTER_FIDUCIAL_NAME;
  static const int ISOCENTER_FIDUCIAL_INDEX;

  enum
  {
    /// Fired if isocenter position changes
    IsocenterModifiedEvent = 62300,
    /// Fired if beam is added
    BeamAdded,
    /// Fired if beam is removed
    BeamRemoved,
    /// Fired if dose engine is changed
    DoseEngineChanged,
    /// Fired if optimization engine is changed
    PlanOptimizerChanged,
    /// Fired if optimization engine is changed
    InversePlanFlagChanged
  };

public:
  static vtkMRMLRTPlanNode *New();
  vtkTypeMacro(vtkMRMLRTPlanNode, vtkMRMLFolderDisplayNode);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  /// Create instance of a GAD node.
  vtkMRMLNode* CreateNodeInstance() override;

  /// Set node attributes from name/value pairs
  void ReadXMLAttributes(const char** atts) override;

  /// Write this node's information to a MRML file in XML format.
  void WriteXML(ostream& of, int indent) override;

  /// Copy the node's attributes to this object
  void Copy(vtkMRMLNode *node) override;

  /// Copy node content (excludes basic data, such a name and node reference)
  vtkMRMLCopyContentMacro(vtkMRMLRTPlanNode);

  /// Get unique node XML tag name (like Volume, Model)
  const char* GetNodeTagName() override { return "RTPlan"; };

  /// Handles events registered in the observer manager
  void ProcessMRMLEvents(vtkObject *caller, unsigned long eventID, void *callData) override;

public:
  /// Get subject hierarchy item associated with this node. Create if missing
  vtkIdType GetPlanSubjectHierarchyItemID();


  /// Get target segment as a closed surface poly data.
  /// If multiple target segments are specified, then they are merged and returned as a single surface.
  vtkSmartPointer<vtkPolyData> GetTargetClosedSurface();

  /// Get merged target segment as a labelmap oriented image data
  vtkSmartPointer<vtkOrientedImageData> GetTargetOrientedImageData();

  /// Get target segment as a labelmap oriented image data
  vtkSmartPointer<vtkOrientedImageData> GetSingleTargetOrientedImageData(const std::string& segmentID);

  /// Add given beam node to plan
  void AddBeam(vtkMRMLRTBeamNode* beam);

  /// Add given proxy beam node to plan
  /// @param proxyBeam - Pointer to the selected beam of the beam sequence node,
  /// the selection process is controlled by a sequence browser node
  void AddProxyBeam(vtkMRMLRTBeamNode* proxyBeam);

  /// Remove given beam node from plan
  void RemoveBeam(vtkMRMLRTBeamNode* beam);
  /// Remove all beam nodes from plan
  void RemoveAllBeams();

  /// Generate new beam name from new beam name prefix and next beam number
  std::string GenerateNewBeamName();

  /// Check validity of current POIs markups fiducial node (whether it contains the default fiducials at the right indices)
  bool IsPoisMarkupsFiducialNodeValid();

// Isocenter parameters
public:
  /// Set isocenter specification
  /// If it's CenterOfTarget, then \sa SetIsocenterToTargetCenter is called to change isocenter to center of target
  /// \param isoSpec The new isocenter specification (CenterOfTarget or ArbitraryPoint)
  void SetIsocenterSpecification(vtkMRMLRTPlanNode::IsocenterSpecificationType isoSpec);
  /// Calculate center of current target and set isocenter to that point
  void SetIsocenterToTargetCenter();

  /// Get center of gravity of target segment, return true if successful
  /// or false if no target segment has been specified
  bool ComputeTargetVolumeCenter(double center[3]);

// Set/get functions
public:
  /// Get beam nodes belonging to this plan
  void GetBeams(vtkCollection* beams);
  /// Get beam nodes belonging to this plan
  void GetBeams(std::vector<vtkMRMLRTBeamNode*>& beams);
  /// Get number of beams
  int GetNumberOfBeams();

  /// Search for a beam of a given name.  Return nullptr if beam not found
  /// Note: beam names *are not* unique within a plan
  vtkMRMLRTBeamNode* GetBeamByName(const std::string& beamName);

  /// Search for a beam with given beam number.  Return nullptr if beam not found
  /// Note: beam numbers *are* unique within a plan
  vtkMRMLRTBeamNode* GetBeamByNumber(int beamNumber);

  /// Get plan reference volume
  vtkMRMLScalarVolumeNode* GetReferenceVolumeNode();
  /// Set plan reference volume
  void SetAndObserveReferenceVolumeNode(vtkMRMLScalarVolumeNode* node);

  /// Get plan POIs (isocenters, weight points, CT reference points, beam entry points)
  vtkMRMLMarkupsFiducialNode* GetPoisMarkupsFiducialNode();
  /// Create plan POIs (isocenters, weight points, CT reference points, beam entry points)
  vtkMRMLMarkupsFiducialNode* CreatePoisMarkupsFiducialNode();
  /// Set plan POIs (isocenters, weight points, CT reference points, beam entry points)
  void SetAndObservePoisMarkupsFiducialNode(vtkMRMLMarkupsFiducialNode* node);
  /// Get isocenter position
  /// \return Success flag
  bool GetIsocenterPosition(double isocenter[3]);
  /// Set isocenter position
  /// \return Success flag
  bool SetIsocenterPosition(double isocenter[3]);

  /// Get plan segmentation (structure set)
  vtkMRMLSegmentationNode* GetSegmentationNode();
  /// Set plan segmentation (structure set)
  void SetAndObserveSegmentationNode(vtkMRMLSegmentationNode* node);

  /// Get target segment ID
  std::vector<std::string> GetTargetSegmentIDs();
  /// Set target segment ID
  void SetTargetSegmentIDs(std::vector<std::string> targetSegmentIDs);

  /// Get body segment ID
  vtkGetStringMacro(BodySegmentID);
  /// Set body segment ID
  vtkSetStringMacro(BodySegmentID);

  /// Get isocenter specification
  vtkGetMacro(IsocenterSpecification, vtkMRMLRTPlanNode::IsocenterSpecificationType);

  /// Get output total dose volume node
  vtkMRMLScalarVolumeNode* GetOutputTotalDoseVolumeNode();
  /// Set output total dose volume node
  void SetAndObserveOutputTotalDoseVolumeNode(vtkMRMLScalarVolumeNode* node);

  /// Get dose reference table node
  vtkMRMLTableNode* GetDoseReferenceTableNode();
  /// Set dose reference table node
  void SetAndObserveDoseReferenceTableNode(vtkMRMLTableNode* node);

  /// Get dose engine name
  vtkGetStringMacro(DoseEngineName);
  /// Set dose engine name (and invoke setting the default beam parameters for the new engine)
  void SetDoseEngineName(const char* engineName);

  // Get optimization engine name
  vtkGetStringMacro(PlanOptimizerName);
  /// Set optimization engine name
  void SetPlanOptimizerName(const char* optimizerName);

  /// Get leaf sequencer name
  vtkGetStringMacro(LeafSequencerName);
  /// Set leaf sequencer name
  vtkSetStringMacro(LeafSequencerName);

  /// Get prescription dose per fraction (Gy)
  vtkGetMacro(RxDose, double);
  /// Set prescription dose per fraction (Gy)
  vtkSetMacro(RxDose, double);

  /// Get number of fractions
  vtkGetMacro(NumberOfFractions, int);
  /// Set number of fractions
  vtkSetClampMacro(NumberOfFractions, int, 1, VTK_INT_MAX);

  /// Get dose grid spacing
  vtkGetVector3Macro(DoseGridSpacing, double);
  /// Set dose grid spacing
  vtkSetVector3Macro(DoseGridSpacing, double);

  /// Set dose grid in one coordinate
  void SetDoseGridSpacingComponent(int index, double value);

  /// Set dose grid to ct grid
  void SetDoseGridSpacingToCTGridSpacing();

  /// Get flag for inverse plan
  vtkGetMacro(InversePlanFlag, bool);
  /// Set flag for inverse plan
  void SetInversePlanFlag(bool InversePlanFlag);

  /// Get flag for ion plan. It follows the radiation mode \sa IsIonRadiationMode
  vtkGetMacro( IonPlanFlag, bool);
  /// Set flag for ion plan. If it does not match the radiation mode, the mode is set to
  /// protons (ion plan) or photons, e.g. for plans from DICOM, which only tell if it is an ion plan.
  void SetIonPlanFlag(bool ionPlanFlag);

  /// Get radiation mode of the plan
  std::string GetRadiationMode() { return this->RadiationMode; };
  /// Set radiation mode of the plan. It also sets the ion plan flag. Known modes are
  /// "photons", "electrons", "VHEE" (very high energy electrons), "positrons", "neutrons" (conventional beams)
  /// and "protons", "helium", "carbon", "oxygen" (ion beams).
  /// Unknown modes are rejected. New modes have to be added to IsIonRadiationMode or IsNonIonRadiationMode.
  void SetRadiationMode(const std::string& radiationMode);

  /// Return true if the radiation mode uses ion beams (DICOM RT Ion Plan)
  static bool IsIonRadiationMode(const std::string& radiationMode);
  /// Return true if the radiation mode uses conventional beams (DICOM RT Plan)
  static bool IsNonIonRadiationMode(const std::string& radiationMode);
  /// Return the translated name of the radiation mode to show to the user
  static std::string GetRadiationModeDisplayName(const std::string& radiationMode);

protected:
  /// Create default plan POIs markups node
  vtkMRMLMarkupsFiducialNode* CreateMarkupsFiducialNode();

  /// Remove the sequence browser and the sequences that animate the given beam, along with the other
  /// proxy nodes they drive. Does nothing for a beam that is not part of a sequence. The beam itself
  /// is not removed. \sa RemoveBeam
  void RemoveSequencesForBeam(vtkMRMLRTBeamNode* beam);

  /// Return true if the plan has beams. Unlike GetNumberOfBeams it has no side effects,
  /// so it can be used while the scene is loaded or the node is not in a scene.
  bool HasBeams();

protected:
  vtkMRMLRTPlanNode();
  ~vtkMRMLRTPlanNode();
  vtkMRMLRTPlanNode(const vtkMRMLRTPlanNode&);
  void operator=(const vtkMRMLRTPlanNode&);

protected:
  /// Get next beam number (for Read, Write XML methods)
  vtkGetMacro(NextBeamNumber, int);
  /// Set next beam number (for Read, Write XML methods)
  vtkSetMacro(NextBeamNumber, int);

  /// Set isocenter specification (for ReadXMLAttributes method)
  void SetIsocenterSpecification(int isocenterSpec);

  /// Prescription dose per fraction (Gy)
  double RxDose{ 1.0 };

  /// Number of fractions. The total prescription dose is RxDose times the number of fractions
  int NumberOfFractions{ 30 };

  /// Target segment IDs in target segmentation node
  std::vector<std::string> TargetSegmentIDs;

  /// Body segment ID in segmentation node
  char* BodySegmentID{ nullptr };

  /// Isocenter specification determining whether it can be an arbitrary point or
  /// always calculated to be at the center of the target structure
  IsocenterSpecificationType IsocenterSpecification{ vtkMRMLRTPlanNode::CenterOfTarget };

  /// Number of the next beam to be created. Incremented on each new beam addition
  int NextBeamNumber{ 1 };

  /// Name of the selected dose engine
  char* DoseEngineName{ nullptr };

  /// Name of the selected plan optimizer
  char* PlanOptimizerName{ nullptr };

  /// Name of the selected leaf sequencer
  char* LeafSequencerName{ nullptr };

  /// Allows user to specify dose volume resolution different from reference volume
  //TODO: Explain here why this is defined in the plan node as well as the beam node
  double DoseGridSpacing[3]{ 5.0, 5.0, 5.0 };

  /// Flag, indicates that a plan node is currently doing inverse planning
  bool InversePlanFlag{ false };

  /// Flag, indicates that a plan node is an ion plan node
  bool IonPlanFlag{ false };

  /// Radiation mode of the plan, named as in pyRadPlan
  std::string RadiationMode{ "photons" };
};

#endif // __vtkMRMLRTPlanNode_h
