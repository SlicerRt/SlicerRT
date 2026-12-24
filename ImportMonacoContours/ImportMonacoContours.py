import os
import re
import logging
import tempfile
import vtk, slicer
import vtkSegmentationCorePython as vtkSegmentationCore
from slicer.ScriptedLoadableModule import *

from slicer.i18n import tr as _

#
# ------------------------------------------------------------------------------
# ImportMonacoContours
# ------------------------------------------------------------------------------
#
class ImportMonacoContours(ScriptedLoadableModule):
  def __init__(self, parent):
    ScriptedLoadableModule.__init__(self, parent)
    self.parent.title = _("Import Monaco contours")
    self.parent.categories = [_("Radiotherapy")]
    self.parent.dependencies = ["DicomRtImportExport"]  # has the rule that turns planar contours into closed surfaces
    self.parent.contributors = ["Ritvik Mod (BIT Mesra)"]
    self.parent.helpText = _("""Load contours of the Elekta Monaco treatment planning system (T.&lt;z&gt;.WC files) as a segmentation.""")
    self.parent.acknowledgementText = """ """
    # The module only registers a file reader, there is nothing to show
    parent.hidden = True

#
# ------------------------------------------------------------------------------
# ImportMonacoContoursFileReader
# ------------------------------------------------------------------------------
#
class ImportMonacoContoursFileReader:
  """Reader plugin (identified by its special name <moduleName>FileReader).
  One file is opened, the whole scan is loaded: all T.<z>.WC files of the folder and the names from contournames.
  """
  def __init__(self, parent):
    self.parent = parent

  def description(self):
    return _("Elekta Monaco contours")

  def fileType(self):
    return "MonacoContours"

  def extensions(self):
    return [_("Elekta Monaco contours") + " (*contournames *.WC)"]

  def canLoadFile(self, filePath):
    isNamesFile = ImportMonacoContoursLogic.isNamesFile(filePath)
    if not isNamesFile and not ImportMonacoContoursLogic.isSliceFile(filePath):
      return False
    try:
      sliceFiles, namesFile = ImportMonacoContoursLogic.findFiles(filePath)
    except OSError:
      return False
    if isNamesFile:
      return len(sliceFiles) > 0
    # Slicer 5.12 and older cannot group files for a Python reader. If a folder is added there, each file is
    # offered on its own, and each slice would load the whole scan again. So only contournames is accepted.
    canGroupFiles = hasattr(slicer, "vtkSlicerScriptedFileReader")
    return canGroupFiles or namesFile is None

  def examineFileList(self, fileNames, properties):
    """Offer the files of a scan as one item if a folder is added (Slicer 5.13 and newer)."""
    scanFiles = [name for name in fileNames if ImportMonacoContoursLogic.isSliceFile(name)]
    if not scanFiles:
      return ""
    folder = os.path.dirname(scanFiles[0])
    scanFiles += [name for name in fileNames if ImportMonacoContoursLogic.isNamesFile(name)]
    scanFiles = [name for name in scanFiles if os.path.dirname(name) == folder]
    archetypeFile = scanFiles[-1]  # contournames, if it is there
    fileNames[:] = [name for name in fileNames if name == archetypeFile or name not in scanFiles]
    return archetypeFile

  def load(self, properties):
    try:
      segmentationNode, warnings = ImportMonacoContoursLogic().loadScan(properties["fileName"], properties.get("name"))
    except (OSError, ValueError) as error:
      self.parent.userMessages().AddMessage(vtk.vtkCommand.ErrorEvent, str(error))
      return False
    for warning in warnings:
      self.parent.userMessages().AddMessage(vtk.vtkCommand.WarningEvent, warning)
    self.parent.loadedNodes = [segmentationNode.GetID()]
    return True

#
# ------------------------------------------------------------------------------
# ImportMonacoContoursLogic
# ------------------------------------------------------------------------------
#
class ImportMonacoContoursLogic(ScriptedLoadableModuleLogic):
  """The files are plain text. There is no public description of them.

  T.<z>.WC has the contours of the slice at z mm: 7 header lines, then for each contour the number of points,
  the structure number and the X,Y pairs in mm. A 0 in place of a number of points is the end. Files of the older
  CMS XiO have only 5 header lines.

  contournames has the structure names: a version, the number of structures, then a fixed number of lines for each
  structure. The first one is the name, the second one starts with the structure number.
  """
  SLICE_FILE_NAME = re.compile(r"T\.(-?\d*\.?\d+)\.WC", re.IGNORECASE | re.ASCII)
  WHOLE_NUMBER = re.compile(r"\s*(-?\d+)\s*", re.ASCII)
  # "3,1.000000,0,1,...": structure number, then a density with a decimal point. The color line of a structure
  # ("5,5,1,1,0,0") starts with a number, too, but it has no decimal point.
  NUMBER_LINE = re.compile(r"\s*(\d+)\s*,\s*\d*\.\d+\s*,", re.ASCII)
  # Lines per structure in contournames for each version. Older versions have 4.
  LINES_PER_STRUCTURE = {"00061027": 7, "00071027": 9}

  #------------------------------------------------------------------------------
  @classmethod
  def isSliceFile(cls, filePath):
    return cls.SLICE_FILE_NAME.fullmatch(os.path.basename(filePath)) is not None

  @staticmethod
  def isNamesFile(filePath):
    return os.path.basename(filePath).lower() == "contournames"

  @classmethod
  def slicePosition(cls, filePath):
    return float(cls.SLICE_FILE_NAME.fullmatch(os.path.basename(filePath)).group(1))

  @classmethod
  def findFiles(cls, filePath):
    """Return the slice files of a scan, sorted by position, and its contournames file (None if it is missing).
    filePath is any file of the scan.
    """
    folder = os.path.dirname(os.path.abspath(filePath))
    filePaths = [os.path.join(folder, fileName) for fileName in os.listdir(folder)]
    sliceFiles = sorted(filter(cls.isSliceFile, filePaths), key=cls.slicePosition)
    return sliceFiles, next(filter(cls.isNamesFile, filePaths), None)

  #------------------------------------------------------------------------------
  @staticmethod
  def readLines(filePath):
    with open(filePath, encoding="latin-1") as textFile:
      return textFile.read().split("\n")

  #------------------------------------------------------------------------------
  @classmethod
  def readSlice(cls, filePath):
    """Return the contours of a slice as a list of (structure number, list of RAS points)."""
    fileName = os.path.basename(filePath)
    z = cls.slicePosition(filePath)
    lines = cls.readLines(filePath)

    def wholeNumber(row, meaning):
      match = cls.WHOLE_NUMBER.fullmatch(lines[row]) if row < len(lines) else None
      if not match:
        raise ValueError(_("{file}, line {line}: expected {meaning}").format(file=fileName, line=row + 1, meaning=meaning))
      return int(match.group(1))

    # A Monaco header has 7 lines, line 6 has several numbers. An XiO header has 5 lines, line 6 is a number of points.
    row = 5 if len(lines) > 5 and cls.WHOLE_NUMBER.fullmatch(lines[5]) else 7
    contours = []
    while True:
      numberOfPoints = wholeNumber(row, _("a number of points"))
      if numberOfPoints == 0:
        return contours  # the lines after the end mark are not contours
      structureNumber = wholeNumber(row + 1, _("a structure number"))
      row += 2
      values = []
      while len(values) < 2 * numberOfPoints and row < len(lines) and "." in lines[row]:
        try:
          values += [float(value) for value in lines[row].replace(",", " ").split()]
        except ValueError:
          raise ValueError(_("{file}, line {line}: expected {meaning}").format(
            file=fileName, line=row + 1, meaning=_("x,y pairs"))) from None
        row += 1
      if len(values) != 2 * numberOfPoints:
        raise ValueError(_("{file}, line {line}: {expected} points expected, {found} found").format(
          file=fileName, line=row, expected=numberOfPoints, found=f"{len(values) / 2:g}"))
      # In the file, X points to the left and Y to the front of the patient
      contours.append((structureNumber, [(-x, y, z) for x, y in zip(values[::2], values[1::2])]))

  #------------------------------------------------------------------------------
  @classmethod
  def readNames(cls, filePath):
    """Return the structure names of a contournames file as {structure number: name}."""
    fileName = os.path.basename(filePath)
    lines = cls.readLines(filePath)
    if len(lines) < 2 or not cls.WHOLE_NUMBER.fullmatch(lines[1]):
      raise ValueError(_("{file}, line {line}: expected {meaning}").format(
        file=fileName, line=2, meaning=_("the number of structures")))
    numberOfStructures = int(lines[1])
    usualSize = cls.LINES_PER_STRUCTURE.get(lines[0].strip(), 4)
    for size in (usualSize, *range(2, 21)):  # try other sizes, because the version may be unknown
      numberLines = [cls.NUMBER_LINE.match(line) for line in lines[3::size][:numberOfStructures]]
      if len(numberLines) == numberOfStructures and all(numberLines):
        return {int(match.group(1)): name.strip() for match, name in zip(numberLines, lines[2::size])}
    raise ValueError(_("{file}: unknown layout").format(file=fileName))

  #------------------------------------------------------------------------------
  @staticmethod
  def createPolyData(contours):
    """Return closed lines, the same as for the contours of a DICOM structure set."""
    points = vtk.vtkPoints()
    lines = vtk.vtkCellArray()
    for contour in contours:
      pointIds = [points.InsertNextPoint(point) for point in contour]
      lines.InsertNextCell(len(pointIds) + 1)
      for pointId in pointIds + pointIds[:1]:
        lines.InsertCellPoint(pointId)
    polyData = vtk.vtkPolyData()
    polyData.SetPoints(points)
    polyData.SetLines(lines)
    return polyData

  #------------------------------------------------------------------------------
  def loadScan(self, filePath, nodeName=None):
    """Load all contours of a scan into a new segmentation node. Return the node and a list of warnings.
    filePath is any file of the scan. An error is raised if one of the slices cannot be read, because a structure
    without one of its slices looks complete, but it is not.
    """
    sliceFiles, namesFile = self.findFiles(filePath)
    contoursByStructure = {}
    for sliceFile in sliceFiles:
      for structureNumber, points in self.readSlice(sliceFile):
        contoursByStructure.setdefault(structureNumber, []).append(points)
    if not contoursByStructure:
      raise ValueError(_("There are no contours in this folder"))

    warnings = []
    names = {}
    if namesFile:
      try:
        names = self.readNames(namesFile)
      except ValueError as error:
        warnings.append(str(error))
    else:
      warnings.append(_("contournames is missing"))
    unnamed = [str(structureNumber) for structureNumber in sorted(contoursByStructure) if not names.get(structureNumber)]
    if unnamed:
      warnings.append(_("Structures without a name: {numbers}").format(numbers=", ".join(unnamed)))

    # Do not name the node after the folder, it may identify the patient
    nodeName = nodeName or slicer.mrmlScene.GenerateUniqueName(_("Monaco contours"))
    segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode", nodeName)
    segmentationNode.CreateDefaultDisplayNodes()
    segmentation = segmentationNode.GetSegmentation()
    planarContourName = vtkSegmentationCore.vtkSegmentationConverter.GetSegmentationPlanarContourRepresentationName()
    segmentation.SetSourceRepresentationName(planarContourName)
    # The thickness of structures that are only on one slice
    positions = sorted({self.slicePosition(sliceFile) for sliceFile in sliceFiles})
    if len(positions) > 1:
      sliceSpacing = min(upper - lower for lower, upper in zip(positions, positions[1:]))
      segmentation.SetConversionParameter("Default slice thickness", str(sliceSpacing))

    for structureNumber in sorted(contoursByStructure):
      segment = vtkSegmentationCore.vtkSegment()
      segment.SetName(names.get(structureNumber) or _("Structure {number}").format(number=structureNumber))
      segment.SetTag("DicomRtImport.RoiNumber", str(structureNumber))  # the same as for DICOM structure sets
      segment.AddRepresentation(planarContourName, self.createPolyData(contoursByStructure[structureNumber]))
      segmentation.AddSegment(segment)

    closedSurfaceName = vtkSegmentationCore.vtkSegmentationConverter.GetSegmentationClosedSurfaceRepresentationName()
    displayNode = segmentationNode.GetDisplayNode()
    displayNode.SetPreferredDisplayRepresentationName3D(closedSurfaceName)
    displayNode.SetPreferredDisplayRepresentationName2D(closedSurfaceName)
    displayNode.SetBackfaceCulling(False)
    displayNode.CalculateAutoOpacitiesForSegments()

    logging.info(f"Loaded {len(contoursByStructure)} structures from {len(sliceFiles)} Monaco contour files")
    return segmentationNode, warnings

#
# ------------------------------------------------------------------------------
# ImportMonacoContoursTest
# ------------------------------------------------------------------------------
#
class ImportMonacoContoursTest(ScriptedLoadableModuleTest):
  """The tests write made-up files with known shapes, so no patient data is needed."""
  # In the files, X points to the left and Y to the front of the patient
  LEFT = (5, [(40, -10), (60, -10), (60, 10), (40, 10)])
  FRONT = (3, [(-5, 70), (5, 70), (5, 80), (-5, 80)])

  def setUp(self):
    slicer.mrmlScene.Clear()
    self.temporaryFolder = tempfile.TemporaryDirectory()
    self.folder = self.temporaryFolder.name

  def runTest(self):
    for test in (self.test_LoadScan, self.test_ClosedSurface, self.test_Names, self.test_XioHeader,
                 self.test_DamagedSlice, self.test_CanLoadFile, self.test_AddFolder):
      self.setUp()
      test()

  #------------------------------------------------------------------------------
  def path(self, fileName):
    return os.path.join(self.folder, fileName)

  def writeFile(self, fileName, lines):
    with open(self.path(fileName), "w") as textFile:
      textFile.write("\n".join(lines) + "\n")

  def writeSlice(self, fileName, contours, monacoHeader=True):
    lines = ["00061013", "", "0", "0", "-90.0, -90.0,  90.0,  90.0"]
    if monacoHeader:
      lines += ["-250.000,-250.000,0.000", "1.000,0.000,0.000,0.000,1.000,0.000"]
    for structureNumber, points in contours:
      lines += [str(len(points)), str(structureNumber), ",".join(f"{x:6.1f},{y:6.1f}" for x, y in points)]
    self.writeFile(fileName, lines + ["0", "0", "0", "Bart"])

  def writeNames(self, version="00041027", names=("NOSE", "PAROTID_L"), numberOfMoreLines=0):
    lines = [version, "2"]
    for structureNumber, otherNumber, name in zip((3, 5), (5, 3), names):
      # The color line starts with a number, too. Here, it is the number of the other structure.
      lines += [name, f"{structureNumber},1.000000,0,1", "General", f"{otherNumber},5,1,1,0,0"]
      lines += ["1", "3,1.000000,0", "0", "0", "0"][:numberOfMoreLines]
    self.writeFile("contournames", lines)

  def writeScan(self):
    # Monaco writes -.5 and not -0.5. The slice at 3.5 mm is missing.
    for fileName in ("T.-2.5.WC", "T.-.5.WC", "T.5.5.WC"):
      self.writeSlice(fileName, [self.LEFT])
    self.writeSlice("T.1.5.WC", [self.LEFT, self.FRONT])
    self.writeNames()

  def load(self, **properties):
    return slicer.util.loadNodeFromFile(self.path("contournames"), "MonacoContours", properties)

  #------------------------------------------------------------------------------
  def test_LoadScan(self):
    self.writeScan()
    segmentationNode = self.load()
    segmentation = segmentationNode.GetSegmentation()
    self.assertEqual(segmentation.GetSourceRepresentationName(), "Planar contour")
    self.assertEqual(segmentation.GetNumberOfSegments(), 2)
    for index, structureNumber, name, bounds, positions in (
        (0, 3, "NOSE", (-5, 5, 70, 80), [1.5]),
        (1, 5, "PAROTID_L", (-60, -40, -10, 10), [-2.5, -0.5, 1.5, 5.5])):
      segment = segmentation.GetNthSegment(index)
      self.assertEqual(segment.GetName(), name)
      tag = vtk.mutable("")
      self.assertTrue(segment.GetTag("DicomRtImport.RoiNumber", tag))
      self.assertEqual(tag.get(), str(structureNumber))
      contours = segment.GetRepresentation("Planar contour")
      self.assertEqual(contours.GetNumberOfLines(), len(positions))
      for contourIndex, position in enumerate(positions):
        contour = contours.GetCell(contourIndex)
        self.assertEqual(contour.GetBounds(), (*bounds, position, position))  # RAS
        self.assertEqual(contour.GetNumberOfPoints(), 5)  # closed: the first point again at the end
        self.assertEqual(contour.GetPointId(0), contour.GetPointId(4))
    self.assertNotEqual(self.load().GetName(), segmentationNode.GetName())
    self.assertEqual(self.load(name="Planning contours").GetName(), "Planning contours")

  #------------------------------------------------------------------------------
  def test_ClosedSurface(self):
    self.writeScan()
    segmentationNode = self.load()
    segmentation = segmentationNode.GetSegmentation()
    self.assertEqual(segmentationNode.GetDisplayNode().GetPreferredDisplayRepresentationName3D(), "Closed surface")
    self.assertEqual(float(segmentation.GetConversionParameter("Default slice thickness")), 2.0)
    self.assertTrue(segmentation.CreateRepresentation("Closed surface"))

  #------------------------------------------------------------------------------
  def test_Names(self):
    def loadNames(fileName="contournames"):
      segmentationNode, warnings = ImportMonacoContoursLogic().loadScan(self.path(fileName))
      segmentation = segmentationNode.GetSegmentation()
      return [segmentation.GetNthSegment(index).GetName() for index in range(segmentation.GetNumberOfSegments())], warnings

    self.writeScan()
    # Newer versions have more lines for each structure
    for version, numberOfMoreLines in (("00041027", 0), ("00061027", 3), ("00071027", 5), ("00091027", 1)):
      self.writeNames(version, numberOfMoreLines=numberOfMoreLines)
      self.assertEqual(loadNames(), (["NOSE", "PAROTID_L"], []), version)
    # Without a name, the number is shown
    self.writeNames(names=("NOSE", ""))
    self.assertEqual(loadNames(), (["NOSE", "Structure 5"], ["Structures without a name: 5"]))
    self.writeFile("contournames", ["00041027", "2", "NOSE", "3,1.000000,0,1"])  # the second structure is missing
    self.assertEqual(loadNames(), (["Structure 3", "Structure 5"],
      ["contournames: unknown layout", "Structures without a name: 3, 5"]))
    os.remove(self.path("contournames"))
    self.assertEqual(loadNames("T.1.5.WC"), (["Structure 3", "Structure 5"],
      ["contournames is missing", "Structures without a name: 3, 5"]))

  #------------------------------------------------------------------------------
  def test_XioHeader(self):
    self.writeScan()
    self.writeSlice("t.7.5.wc", [self.LEFT], monacoHeader=False)
    segment = self.load().GetSegmentation().GetNthSegment(1)
    self.assertEqual(segment.GetRepresentation("Planar contour").GetNumberOfLines(), 5)

  #------------------------------------------------------------------------------
  def test_DamagedSlice(self):
    # Nothing is loaded, and the message names the file and the line
    self.writeScan()
    for lines, message in (
        (["4", "5", "40.0,-10.0,60.0,-10.0", "0"], "T.7.5.WC, line 10: 4 points expected, 2 found"),
        (["2", "5", "40.0,-10.0,60.0,-10.0,60.0,10.0", "0"], "T.7.5.WC, line 10: 2 points expected, 3 found"),
        (["2", "5", "40.0,-10.0,60.0,-1x.0", "0"], "T.7.5.WC, line 10: expected x,y pairs"),
        (["2", "PAROTID_L"], "T.7.5.WC, line 9: expected a structure number"),
        (["2", "5", "40.0,-10.0,60.0,-10.0"], "T.7.5.WC, line 11: expected a number of points")):
      self.writeFile("T.7.5.WC", ["00061013", "", "0", "0", "0", "0,0,0", "1,0,0,0,1,0"] + lines)
      with self.assertRaisesRegex(RuntimeError, re.escape(message)):
        self.load()
      self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLSegmentationNode"), 0)

  #------------------------------------------------------------------------------
  def test_CanLoadFile(self):
    def canLoadFile(fileName):
      return "Elekta Monaco contours" in slicer.app.coreIOManager().fileDescriptions(self.path(fileName))

    self.writeNames()
    self.assertFalse(canLoadFile("contournames"))  # there are no slices
    self.writeScan()
    self.writeFile("T.log.WC", ["This is not a slice"])
    self.assertTrue(canLoadFile("contournames"))
    self.assertFalse(canLoadFile("T.log.WC"))
    self.assertEqual(canLoadFile("T.1.5.WC"), hasattr(slicer, "vtkSlicerScriptedFileReader"))
    os.remove(self.path("contournames"))
    self.assertTrue(canLoadFile("T.1.5.WC"))

  #------------------------------------------------------------------------------
  def test_AddFolder(self):
    if not hasattr(slicer, "vtkSlicerScriptedFileReader"):
      self.skipTest("Slicer 5.12 and older cannot group files for a Python reader")
    self.writeScan()
    otherFiles = [self.path("readme.txt"), self.path("OtherScan/T.1.5.WC"), self.path("OtherScan/contournames")]
    fileNames = [self.path(fileName) for fileName in sorted(os.listdir(self.folder))] + otherFiles
    properties = slicer.vtkMRMLIOProperties()
    reader = slicer.app.applicationLogic().GetFileIOManager().ExamineFileList(fileNames, properties)
    self.assertEqual(reader.GetFileType(), "MonacoContours")
    self.assertEqual(properties.GetStringProperty("fileName"), self.path("contournames"))
    self.assertEqual(fileNames, [self.path("contournames")] + otherFiles)
