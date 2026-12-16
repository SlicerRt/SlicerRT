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

#ifndef __vtkMRMLRTBeamNode_h
#define __vtkMRMLRTBeamNode_h

// Beams includes
#include "vtkSlicerBeamsModuleMRMLExport.h"

// MRML includes
#include <vtkMRMLModelNode.h>

// ITK includes
#include <itkeigen/Eigen/SparseCore>

// VTK includes
#include <vtkObject.h>
#include <vtkSmartPointer.h>
#include <vtkDoubleArray.h>
#include <vtkIntArray.h>
#include <vtkFieldData.h>

class vtkPolyData;
class vtkMRMLScene;
class vtkMRMLTableNode;
class vtkMRMLRTPlanNode;
class vtkMRMLScalarVolumeNode;
class vtkMRMLSegmentationNode;
class vtkMRMLLinearTransformNode;


/// \ingroup SlicerRt_QtModules_Beams
class VTK_SLICER_BEAMS_MODULE_MRML_EXPORT vtkMRMLRTBeamNode : public vtkMRMLModelNode
{
public:
  static const char* NEW_BEAM_NODE_NAME_PREFIX;
  static const char* BEAM_TRANSFORM_NODE_NAME_POSTFIX;
  /// Prefix of the attributes that store how the dose influence matrix was calculated, set by the dose engine:
  /// DoseEngine (name), RadiationMode, Isocenter (RAS, "x y z"), GantryAngle, CouchAngle (degrees) and the
  /// dose engine settings of the plan under their parameter name (e.g. "DoseInfluenceMatrix.bixel_width").
  /// Removed when the matrix is set. \sa SetDoseInfluenceMatrixFromTriplets
  static const char* DOSE_INFLUENCE_MATRIX_ATTRIBUTE_PREFIX;

  enum
  {
    /// Fired if beam geometry (beam model) needs to be updated
    BeamGeometryModified = 62200,
    /// Fired if beam transform needs to be updated
    BeamTransformModified,
    /// Invoke if the beam is to be cloned.
    /// External Beam Planning logic processes the event if exists
    CloningRequested
  };

  /// Value and index vector to create dose influence matrix
  typedef std::vector<double> DoseInfluenceMatrixValueVector;
  typedef std::vector<int> DoseInfluenceMatrixIndexVector;
  typedef Eigen::SparseMatrix<double, Eigen::ColMajor, int> DoseInfluenceMatrixType;

public:
  static vtkMRMLRTBeamNode *New();
  vtkTypeMacro(vtkMRMLRTBeamNode,vtkMRMLModelNode);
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
  vtkMRMLCopyContentMacro(vtkMRMLRTBeamNode);

  /// Make sure display node and transform node are present and valid
  void SetScene(vtkMRMLScene* scene) override;

  /// Get unique node XML tag name (like Volume, Model)
  const char* GetNodeTagName() override { return "RTBeam"; };

  /// Create and observe default display node
  void CreateDefaultDisplayNodes() override;

  /// Create transform node that places the beam poly data in the right position based on geometry.
  /// Only creates it if missing
  virtual void CreateDefaultTransformNode();

  /// Create transform node that places the beam poly data in the right position based on geometry.
  /// Always creates a new transform node.
  virtual void CreateNewBeamTransformNode();

  /// Create transform node that places the beam poly data in the right position based on geometry.
  /// Always creates a new transform node.
  /// This method is used only in vtkSlicerDicomRtImportExportModuleLogic::vtkInternal::LoadDynamicBeamSequence
  virtual vtkMRMLLinearTransformNode* CreateBeamTransformNode(vtkMRMLScene *externalScene);

  /// Update beam poly data based on beam geometry parameters (jaws, MLC)
  void UpdateGeometry();

  /// Invoke cloning requested event. External Beam Planning logic processes the event and
  /// clones the beam if exists
  void RequestCloning();

public:
  /// Get parent plan node
  vtkMRMLRTPlanNode* GetParentPlanNode();

  /// Get MLC boundary and position table node
  vtkMRMLTableNode* GetMultiLeafCollimatorTableNode();
  /// Set and observe MLC boundary and position table node
  /// Triggers \sa BeamGeometryModified event and re-generation of beam model
  void SetAndObserveMultiLeafCollimatorTableNode(vtkMRMLTableNode* node);

  /// Get DRR volume node
  vtkMRMLScalarVolumeNode* GetDRRVolumeNode();
  /// Set and observe DRR volume node
  void SetAndObserveDRRVolumeNode(vtkMRMLScalarVolumeNode* node);

  /// Get contour BEV node
  vtkMRMLScalarVolumeNode* GetContourBEVVolumeNode();
  /// Set and observe contour BEV node
  void SetAndObserveContourBEVVolumeNode(vtkMRMLScalarVolumeNode* node);

  /// Get isocenter position from parent plan
  /// \return Success flag
  bool GetPlanIsocenterPosition(double isocenter[3]);

  /// Calculate source position using gantry angle, SAD, and isocenter
  /// \return Success flag
  bool GetSourcePosition(double source[3]);

// Beam parameters
public:
  /// Get beam number
  vtkGetMacro(BeamNumber, int);
  /// Set beam number
  vtkSetMacro(BeamNumber, int);

  /// Get beam description
  vtkGetStringMacro(BeamDescription);
  /// Set beam description
  vtkSetStringMacro(BeamDescription);

  /// Get X1 jaw position
  vtkGetMacro(X1Jaw, double);
  /// Set X1 jaw position. Triggers \sa BeamGeometryModified event and re-generation of beam model
  void SetX1Jaw(double x1Jaw);

  /// Get X2 jaw position
  vtkGetMacro(X2Jaw, double);
  /// Set X2 jaw position. Triggers \sa BeamGeometryModified event and re-generation of beam model
  void SetX2Jaw(double x2Jaw);

  /// Get Y1 jaw position
  vtkGetMacro(Y1Jaw, double);
  /// Set Y1 jaw position. Triggers \sa BeamGeometryModified event and re-generation of beam model
  void SetY1Jaw(double y1Jaw);

  /// Get Y2 jaw position
  vtkGetMacro(Y2Jaw, double);
  /// Set Y2 jaw position. Triggers \sa BeamGeometryModified event and re-generation of beam model
  void SetY2Jaw(double y2Jaw);

  /// Get source-axis distance
  vtkGetMacro(SAD, double);
  /// Set source-axis distance. Triggers \sa BeamGeometryModified event and re-generation of beam model
  void SetSAD(double sad);

  /// Get gantry angle
  vtkGetMacro(GantryAngle, double);
  /// Set gantry angle. Triggers \sa BeamTransformModified event and re-generation of beam model
  void SetGantryAngle(double angle);

  /// Get collimator angle
  vtkGetMacro(CollimatorAngle, double);
  /// Set collimator angle. Triggers \sa BeamTransformModified event and re-generation of beam model
  void SetCollimatorAngle(double angle);

  /// Get couch angle
  vtkGetMacro(CouchAngle, double);
  /// Set couch angle. Triggers \sa BeamTransformModified event and re-generation of beam model
  void SetCouchAngle(double angle);

  /// Get beam weight
  vtkGetMacro(BeamWeight, double);
  /// Set beam weight
  vtkSetMacro(BeamWeight, double);

  /// Get beam energy
  vtkGetMacro(BeamEnergy, double);
  /// Set beam energy
  vtkSetMacro(BeamEnergy, double);

  /// Get source to jaws X distance
  vtkGetMacro(SourceToJawsDistanceX, double);
  /// Set source to jaws X distance. Triggers \sa BeamTransformModified event and re-generation of beam model
  void SetSourceToJawsDistanceX(double distance);

  /// Get source to jaws Y distance
  vtkGetMacro(SourceToJawsDistanceY, double);
  /// Set source to jaws Y distance. Triggers \sa BeamTransformModified event and re-generation of beam model
  void SetSourceToJawsDistanceY(double distance);

  /// Get source to multi-leaf collimator distance
  vtkGetMacro(SourceToMultiLeafCollimatorDistance, double);
  /// Set source to multi-leaf collimator distance. Triggers \sa BeamTransformModified event and re-generation of beam model
  void SetSourceToMultiLeafCollimatorDistance(double distance);

  /// Get control point isocenter position flag
  vtkGetMacro(IsocenterPositionFlag, bool);
  /// Set control point isocenter position flag
  void SetIsocenterPositionFlag(bool isocenterIsPresent);

  /// Get control point isocenter position in RAS
  vtkGetVector3Macro(IsocenterPosition, double);
  /// Set control point isocenter position in RAS
  void SetIsocenterPosition(double isocenterPosition[3]);
  void SetIsocenterPosition(const std::array< double, 3 >& isocenterPosition);

  /// Get Dose influence matrix (sparse matrix)
  vtkGetMacro(DoseInfluenceMatrix, DoseInfluenceMatrixType);

  /// Get the number of rows in dose influence matrix
  int GetDoseInfluenceMatrixRowCount();
  /// Get the number of columns in dose influence matrix
  int GetDoseInfluenceMatrixColumnCount();
  /// Get the number of non-zero elements in dose influence matrix
  int GetDoseInfluenceMatrixNumberOfNonZeroElements();
  /// Get dose influence matrix sparsity (number of non-zero elements divided by total number of elements)
  double GetDoseInfluenceMatrixSparsity();

  /// Get dose grid dimensions (on which the dose influence matrix is defined)
  vtkGetVector3Macro(DoseGridDim, int);
  /// Set dose grid dimensions (on which the dose influence matrix is defined)
  vtkSetVector3Macro(DoseGridDim, int);

  /// Get dose grid spacing (on which the dose influence matrix is defined)
  vtkGetVector3Macro(DoseGridSpacing, double);
  /// Set dose grid spacing (on which the dose influence matrix is defined)
  vtkSetVector3Macro(DoseGridSpacing, double);

  /// Get dose grid origin in RAS (on which the dose influence matrix is defined) \sa HasDoseGridOrigin
  vtkGetVector3Macro(DoseGridOrigin, double);
  /// Whether the dose engine set the dose grid origin. Otherwise the origin of the reference volume is assumed.
  vtkGetMacro(HasDoseGridOrigin, bool);

  /// Set dose influence matrix from triplets (optional setting of corresponding dose grid dimensions, spacing and origin in RAS).
  /// Removes the optimized fluence and the attributes of the previous matrix \sa DOSE_INFLUENCE_MATRIX_ATTRIBUTE_PREFIX
  void SetDoseInfluenceMatrixFromTriplets(
    int numRows, int numCols,
    DoseInfluenceMatrixIndexVector& rows,
    DoseInfluenceMatrixIndexVector& columns,
    DoseInfluenceMatrixValueVector& values,
    int* doseGridDim = nullptr,
    double* doseGridSpacing = nullptr,
    double* doseGridOrigin = nullptr
  );
  /// Get dose influence matrix as triplets
  vtkSmartPointer<vtkDoubleArray> GetDoseInfluenceMatrixTriplets();

  /// Get dose influence matrix Data
  vtkSmartPointer<vtkDoubleArray> GetDoseInfluenceMatrixData();
  /// Get dose influence matrix Indices
  vtkSmartPointer<vtkIntArray> GetDoseInfluenceMatrixIndices();
  /// Get dose influence matrix Indptr
  vtkSmartPointer<vtkIntArray> GetDoseInfluenceMatrixIndptr();

  /// Get dose influence matrix field data (to call from Python)
  vtkSmartPointer<vtkFieldData> GetDoseInfluenceMatrixFieldData();

  /// Get the optimized fluence: one weight per dose influence matrix column (bixel)
  std::vector<double> GetOptimizedFluence() { return this->OptimizedFluence; }
  /// Set the optimized fluence. Set by the plan optimizers, cleared when the dose influence matrix changes
  void SetOptimizedFluence(const std::vector<double>& fluence);
  /// Remove the optimized fluence
  void RemoveOptimizedFluence();
  /// True if the beam has an optimized fluence
  bool HasOptimizedFluence() { return !this->OptimizedFluence.empty(); }

protected:
  /// Create beam model from beam parameters, supporting MLC leaves
  /// \param beamModelPolyData Output polydata. If none given then the beam node's own polydata is used
  virtual void CreateBeamPolyData(vtkPolyData* beamModelPolyData=nullptr);

protected:
  vtkMRMLRTBeamNode();
  ~vtkMRMLRTBeamNode();
  vtkMRMLRTBeamNode(const vtkMRMLRTBeamNode&);
  void operator=(const vtkMRMLRTBeamNode&);

// Beam properties
protected:
  /// Beam number
  int  BeamNumber{ -1 };
  /// Beam description
  char* BeamDescription{ nullptr };
  /// Beam weight, taken into account when accumulating per-beam doses
  double BeamWeight{ 1.0 };
  /// Beam energy
  double BeamEnergy{ -1.0 };

  /// X1 jaw position
  double X1Jaw{ -100.0 };
  /// X2 jaw position
  double X2Jaw{ 100.0 };
  /// Y1 jaw position
  double Y1Jaw{ -100.0 };
  /// Y2 jaw position
  double Y2Jaw{ 100.0 };
  /// Source-axis distance
  double SAD{ 2000.0 };

  /// distance from source to beam limiting device X, ASYMX
  double SourceToJawsDistanceX{ 500.0 };
  /// distance from source to beam limiting device Y, ASYMY
  double SourceToJawsDistanceY{ 500.0 };
  /// distance from source to beam limiting device MLCX, MLCY
  double SourceToMultiLeafCollimatorDistance{ 400.0 };

  /// Gantry angle
  double GantryAngle{ 0.0 };
  /// Collimator angle
  double CollimatorAngle{ 0.0 };
  /// Couch angle
  double CouchAngle{ 0.0 };

  /// Isocenter position flag
  /// true if control point isocenter position is present, false otherwise
  bool IsocenterPositionFlag{ false };
  /// Control point isocenter position
  double IsocenterPosition[3]{ 0.0, 0.0, 0.0 };

  /// Dose influence matrix
  DoseInfluenceMatrixType DoseInfluenceMatrix;

  /// Dose grid dimensions (on which the dose influence matrix is defined)
  int DoseGridDim[3]{ -1, -1, -1 };
  /// Dose grid spacing (on which the dose influence matrix is defined)
  double DoseGridSpacing[3]{ -1, -1, -1 };
  /// Dose grid origin in RAS (on which the dose influence matrix is defined)
  double DoseGridOrigin[3]{ 0.0, 0.0, 0.0 };
  /// Whether DoseGridOrigin was set with the dose influence matrix
  bool HasDoseGridOrigin{ false };

  /// Optimized bixel weights, in the column order of the dose influence matrix
  std::vector<double> OptimizedFluence;

protected:

  /// Visible multi-leaf collimator points
  typedef std::vector< std::pair< double, double > > MLCVisiblePointVector;
  /// Multi-leaf collimator boundary position parameters
  typedef std::vector< std::array< double, 4 > > MLCBoundaryPositionVector;
  /// Start and stop border of multi-leaf collimator opened section
  typedef std::vector< std::pair< MLCBoundaryPositionVector::iterator, MLCBoundaryPositionVector::iterator > > MLCSectionVector;

  /// \brief Create visible points of MLC enclosure (perimeter)
  ///  in IEC BEAM LIMITING DEVICE coordinate axis (isocenter plane)
  void CreateMLCPointsFromSectionBorder( double jawBegin, double jawEnd,
    bool mlcType, const MLCSectionVector::value_type& sectionBorder,
    MLCVisiblePointVector& side12);
};

#endif // __vtkMRMLRTBeamNode_h
