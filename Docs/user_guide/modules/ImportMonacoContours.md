# Import Monaco Contours

The ImportMonacoContours module loads contours of the Elekta Monaco treatment planning system as a segmentation. It reads the files that Monaco stores for each scan, so no DICOM export is needed. Files of the older CMS XiO are supported, too.

The module does not have a GUI. It adds a file reader to the "Add data" window.

Authors: Ritvik Mod (BIT Mesra)

## Use Cases

Load contours from an archive that has only the files of the treatment planning system

## How to load contours

The files of a scan have to be in the same folder:
- `T.<z>.WC`: contours of the slice at z mm, for example `T.-12.5.WC`
- `contournames`: names of the structures

Steps:
1. Load the planning CT. Contours are in the same coordinate system.
2. Click "Add data", then "Choose File(s) to Add", and select `contournames`. If this file is missing, select one of the `.WC` files. All slices in the folder are loaded.

In Slicer 5.13 and newer, "Choose Directory to Add" works, too. Each scan is listed as one item.

If a slice cannot be read then nothing is loaded, and an error message shows the file and the line. Structures that have no name are called "Structure" and their number.

## Limitations

- The patient has to be in head first supine position. The files do not contain the patient position.
- Structure colors are not imported.

## Information for developers

- [Description of the file format and a generator for test files](https://github.com/Ritvik-Mod/monaco-wc)
- Segments have planar contours as source representation and the `DicomRtImport.RoiNumber` tag, the same as segments that are loaded from a DICOM structure set
