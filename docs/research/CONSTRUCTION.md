# Construction objects in other programs

Date: 2027-01-02. We read only the help pages of these programs, and used only the ideas. The code is our own, with functions of OpenCASCADE.

| Way to make the object | Inventor | Pro/E, Creo | CATIA V5 | OccuCAD |
|---|---|---|---|---|
| Plane: distance, parallel through a point | yes | yes | yes | yes |
| Plane: angle about a line | yes | yes | yes | yes |
| Plane: between two planes, half of an angle | middle only | yes | between | yes |
| Plane: three points, two lines, line and point | yes | yes | yes | yes |
| Plane: between two axes | no | no | no | yes |
| Plane: tangent to a round face | yes | yes | yes | yes, also to two cylinders |
| Plane: across a curve | yes | yes | yes | yes |
| Plane: smallest distances from many points | no | no | yes | yes |
| Plane: from an equation | no | no | yes | no: use a distance and an angle |
| Axis: edge, round face, two points, two planes | yes | yes | yes | yes |
| Axis: tangent or normal to a curve or a face, half of an angle | some | yes | yes | yes |
| Point: corner, curve, center, where items meet | yes | yes | yes | yes |
| Point: movement from a position | yes | yes | yes | yes |
| More than one object in one step | no | yes | yes | no |

"no" for a different program means that its page below does not show it.

## Sources

- Inventor: [work planes](https://help.autodesk.com/cloudhelp/2015/ENU/Inventor-Help/files/GUID-0B495A4A-C067-4E81-AA69-D840686D8020.htm), [work features](https://help.autodesk.com/cloudhelp/2020/ENU/Inventor-Help/files/GUID-045A1EA5-DCEF-4998-B832-DB2B2C8CF7F5.htm)
- Creo, the new name of Pro/E: [datum planes](https://support.ptc.com/help/creo/creo_pma/r9.0/usascii/part_modeling/part_modeling/About_the_Datum_Planes_User_Interface.html), [datum axes](https://support.ptc.com/help/creo/creo_pma/r9.0/usascii/part_modeling/part_modeling/About_the_Datum_Axes_User_Interface.html), [datum points](https://support.ptc.com/help/creo/creo_pma/r9.0/usascii/part_modeling/part_modeling/About_the_Datum_Point_Feature.html)
- CATIA V5: [wireframe and surface guide](https://www.staff.city.ac.uk/~ra600/ME2105/Catia%20course/CATIA%20Tutorials/wfsug_C2/wfsugbt0100.htm)
