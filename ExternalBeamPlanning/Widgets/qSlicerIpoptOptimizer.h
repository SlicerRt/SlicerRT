#ifndef __qSlicerIpoptOptimizer_h
#define __qSlicerIpoptOptimizer_h

// ExternalBeamPlanning includes
#include "qSlicerAbstractPlanOptimizer.h"
#include "qSlicerExternalBeamPlanningModuleWidgetsExport.h"

// Qt includes
#include <QList>
#include <QMap>
#include <QVariant>
#include <QString>

// IPOPT includes
#include "IpIpoptApplication.hpp"
#include "IpTNLP.hpp"
#include "IpSolveStatistics.hpp"

// STL includes
#include <vector>
#include <map>
#include <functional>
#include <memory>

#include <vtkSmartPointer.h>

using namespace Ipopt;

class qSlicerIpoptOptimizerPrivate;
class vtkMRMLRTPlanNode;
class vtkMRMLRTObjectiveNode;
class vtkMRMLScalarVolumeNode;

/// \brief Interior Point Optimizer using IPOPT
///
/// Integrates the IPOPT solver with the SlicerRT plan optimization framework.
/// Inherits from qSlicerAbstractPlanOptimizer so it can be registered with the
/// plugin handler and invoked through the ExternalBeamPlanning module UI.
class Q_SLICER_MODULE_EXTERNALBEAMPLANNING_WIDGETS_EXPORT qSlicerIpoptOptimizer
  : public qSlicerAbstractPlanOptimizer
{
  Q_OBJECT

public:
  typedef qSlicerAbstractPlanOptimizer Superclass;

  explicit qSlicerIpoptOptimizer(QObject* parent = nullptr);
  ~qSlicerIpoptOptimizer() override;

  /// Short name for node names \sa SHORT_NAME
  QString shortName()const override { return SHORT_NAME; }

  static const QString NAME;
  static const QString SHORT_NAME;
  static const bool GPU_COMPATIBLE;
  static const bool ALLOW_KEYBOARD_CANCEL;

  static const double DEFAULT_ABS_OBJ_TOL;
  static const int DEFAULT_MAX_ITER;
  static const double DEFAULT_MAX_TIME;

  /// Register all available objective and constraint types.
  void setAvailableObjectives() override;

public:
  using Array = std::vector<double>;
  using ObjectiveFunction = std::function<double(const Array&)>;
  using GradientFunction = std::function<Array(const Array&)>;

  struct Options {
    int print_level = 5;
    QString print_user_options = "no";
    QString print_options_documentation = "no";
    double tol = 1e-10;
    double dual_inf_tol = 1e-4;
    double constr_viol_tol = 1e-4;
    double compl_inf_tol = 1e-4;
    int acceptable_iter = 5;
    double acceptable_tol = DEFAULT_ABS_OBJ_TOL;
    double acceptable_constr_viol_tol = 1e-4;
    double acceptable_dual_inf_tol = 1e10;
    double acceptable_compl_inf_tol = 1e10;
    double acceptable_obj_change_tol = 1e-4;
    int max_iter = DEFAULT_MAX_ITER;
    int max_resto_iter = 2000;
    double max_cpu_time = DEFAULT_MAX_TIME;
    QString mu_strategy = "adaptive";
    QString hessian_approximation = "limited-memory";
    int limited_memory_max_history = 50;
    QString limited_memory_initialization = "scalar2";
    QString linear_solver = "mumps";
    QString print_timing_statistics = "yes";
  };

  struct Result {
    Array solution;
    ApplicationReturnStatus status;
    double final_objective_value = 0.0;
    int iteration_count = 0;
    bool success = false;
  };

public slots:
  void setMaxIterations(int maxIter);
  void setMaxTime(double maxTime);
  void setAbsoluteObjectiveTolerance(double tol);
  void setOption(const QString& key, const QVariant& value);

  void setObjectiveFunction(ObjectiveFunction func);
  void setGradientFunction(GradientFunction func);

  /// Set the sparse Jacobian pattern from Python as (iRow, jCol) pairs in
  /// row-major order. When set before solve(), C++ computes Jacobian values
  /// only for these entries instead of the full dense m×n matrix.
  void setConstraintJacobianSparsity(const QList<int>& iRow, const QList<int>& jCol);

  /// Python-friendly interface: build the objective from per-structure D matrices.
  /// Call clearStructureTerms(), then addStructureTerm() once per structure,
  /// then solveProblem(). No need to set objective/gradient functions manually.
  ///
  /// \param data    Nonzero values of D (CSR)
  /// \param rowInd  Row index per nonzero
  /// \param colInd  Column index per nonzero
  /// \param nVoxels Number of rows (voxels in this structure)
  /// \param nBixels Number of columns (total bixels)
  /// \param objectiveType "SquaredOverdosing", "SquaredUnderdosing", or "SquaredDeviation"
  /// \param bound   d_max / d_min / d_ref depending on objective type
  /// \param weight  Penalty weight
  void addStructureTerm(const QList<double>& data, const QList<int>& rowInd,
                        const QList<int>& colInd, int nVoxels, int nBixels,
                        const QString& objectiveType, double bound, double weight);

  /// Python-friendly interface: add a hard dose constraint enforced by IPOPT.
  /// Uses a logsumexp smooth approximation (one constraint row per call).
  ///
  /// \param constraintType "MaxDose" → D·w ≤ bound (max dose limit)
  ///                       "MinDose" → D·w ≥ bound (min dose coverage)
  /// \param smoothingT     Logsumexp temperature (Gy). Smaller = tighter
  ///                       approximation. Default 1e-3 matches the value used
  ///                       by qSlicerMinMaxDoseConstraint and matRad.
  void addStructureConstraint(const QList<double>& data, const QList<int>& rowInd,
                               const QList<int>& colInd, int nVoxels, int nBixels,
                               const QString& constraintType, double bound,
                               double smoothingT = 1e-3);
  void clearStructureTerms();

  /// Python-friendly solve: runs IPOPT and returns true on success.
  /// Retrieve the solution afterwards with getSolution().
  bool solve(const QList<double>& x0);
  QList<double> getSolution() const;

public:
  Result solveProblem(const Array& x0);

  Options getOptions() const;
  void setOptions(const Options& options);

  Result getLastResult() const;

signals:
  void iterationUpdate(int iteration, double objectiveValue);
  void optimizationCompleted(bool success, const QString& message);

protected:
  /// Called by the ExternalBeamPlanning module to run the optimizer on a plan.
  QString optimizePlanUsingOptimizer(
    vtkMRMLRTPlanNode* planNode,
    std::vector<vtkSmartPointer<vtkMRMLRTObjectiveNode>> objectives,
    vtkMRMLScalarVolumeNode* resultOptimizationVolumeNode) override;

private:
  QScopedPointer<qSlicerIpoptOptimizerPrivate> d_ptr;
  Q_DECLARE_PRIVATE(qSlicerIpoptOptimizer);
  Q_DISABLE_COPY(qSlicerIpoptOptimizer);

  class IpoptProblem;
  friend class IpoptProblem;
};

#endif
