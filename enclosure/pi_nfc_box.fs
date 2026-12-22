FeatureScript 3149;
import(path : "onshape/std/common.fs", version : "3149.0");

// Raspberry Pi 3B NFC box: snap-fit lid, screw standoffs, port cutouts. Pi layout is in mm from the board corner nearest power + SD card.
function block(context is Context, id is Id, a is Vector, b is Vector) { fCuboid(context, id, { "corner1" : a * millimeter, "corner2" : b * millimeter }); }
function prism(context is Context, id is Id, x0 is number, x1 is number, pts is array) { const pl = plane(vector(x0, 0, 0) * millimeter, vector(1, 0, 0), vector(0, 1, 0)); const sk = newSketchOnPlane(context, id + "sk", { "sketchPlane" : pl }); var p = []; for (var q in pts) { p = append(p, vector(q[0], q[1]) * millimeter); } p = append(p, p[0]); skPolyline(sk, "poly", { "points" : p }); skSolve(sk); opExtrude(context, id + "ex", { "entities" : qSketchRegion(id + "sk"), "direction" : pl.normal, "endBound" : BoundingType.BLIND, "endDepth" : (x1 - x0) * millimeter }); opDeleteBodies(context, id + "del", { "entities" : qCreatedBy(id + "sk", EntityType.BODY) }); }
function combine(context is Context, id is Id, target is Query, toolIds is array, op is BooleanOperationType) { var t = []; for (var i in toolIds) { t = append(t, qBodyType(qCreatedBy(i, EntityType.BODY), BodyType.SOLID)); } if (op == BooleanOperationType.UNION) { opBoolean(context, id, { "tools" : qUnion(append([target], qUnion(t))), "operationType" : op }); } else { opBoolean(context, id, { "tools" : qUnion(t), "targets" : target, "operationType" : op }); } }
annotation { "Feature Type Name" : "Pi NFC Box" }
export const piNfcBox = defineFeature(function(context is Context, id is Id, definition is map)
precondition {
annotation { "Name" : "Box length" } isLength(definition.boxL, { (inch) : [5.5, 7, 12] } as LengthBoundSpec);
annotation { "Name" : "Box width (phone width)" } isLength(definition.boxW, { (inch) : [2.6, 3.5, 8] } as LengthBoundSpec);
annotation { "Name" : "Box height (without lid)" } isLength(definition.boxH, { (inch) : [1.5, 2, 4] } as LengthBoundSpec);
annotation { "Name" : "Lid gap per side" } isLength(definition.gap, { (millimeter) : [0.05, 0.25, 0.6] } as LengthBoundSpec);
annotation { "Name" : "Standoff height" } isLength(definition.so, { (millimeter) : [3, 5, 10] } as LengthBoundSpec);
annotation { "Name" : "Standoff screw hole" } isLength(definition.pilot, { (millimeter) : [1.5, 2.2, 3] } as LengthBoundSpec);
annotation { "Name" : "LED hole diameter" } isLength(definition.led, { (millimeter) : [2, 5.3, 12] } as LengthBoundSpec);
}
{
const L = definition.boxL / millimeter; const W = definition.boxW / millimeter; const H = definition.boxH / millimeter; const g = definition.gap / millimeter; const so = definition.so / millimeter; const pr = definition.pilot / millimeter / 2; const w = 2.54;
const bx = L - w - 88; const by = w + 0.5; const bz = w + so; const Z = vector(0, 0, 1);
block(context, id + "outer", vector(0, 0, 0), vector(L, W, H));
opFillet(context, id + "round", { "entities" : qParallelEdges(qCreatedBy(id + "outer", EntityType.EDGE), Z), "radius" : 3 * millimeter });
const boxBody = qBodyType(qCreatedBy(id + "outer", EntityType.BODY), BodyType.SOLID);
block(context, id + "cav", vector(w, w, w), vector(L - w, W - w, H + 5));
block(context, id + "frontC", vector(bx + 2, -1, bz - 1.5), vector(bx + 61, w + 1, bz + 13));
block(context, id + "endC", vector(L - w - 1, by + 0.3, bz - 1.5), vector(L + 1, by + 56, bz + 20.5));
block(context, id + "pry", vector(-1, W / 2 - 10, H - 1.5), vector(1.2, W / 2 + 10, H + 1));
var cuts = [id + "cav", id + "frontC", id + "endC", id + "pry"];
const zc = H - 3.5; const wall = [w, W - w]; const sgn = [1, -1]; const mid = [L * 0.25, L * 0.75];
for (var i in [0, 1]) { for (var j in [0, 1]) { const n = "groove" ~ i ~ j; prism(context, id + n, mid[j] - 13, mid[j] + 13, [[wall[i] + sgn[i] * 0.1, zc - 0.75], [wall[i] + sgn[i] * 0.1, zc + 0.75], [wall[i] - sgn[i] * 0.55, zc]]); cuts = append(cuts, id + n); } }
combine(context, id + "cut1", boxBody, cuts, BooleanOperationType.SUBTRACTION);
var posts = []; var holes = []; const hx = [3.5, 61.5]; const hy = [3.5, 52.5];
for (var i in [0, 1]) { for (var j in [0, 1]) { const n = "" ~ i ~ j; const c = vector(bx + hx[i], by + hy[j], 0); fCylinder(context, id + ("post" ~ n), { "bottomCenter" : (c + vector(0, 0, w - 0.5)) * millimeter, "topCenter" : (c + vector(0, 0, bz)) * millimeter, "radius" : 3 * millimeter }); fCylinder(context, id + ("hole" ~ n), { "bottomCenter" : (c + vector(0, 0, 1.2)) * millimeter, "topCenter" : (c + vector(0, 0, bz + 1)) * millimeter, "radius" : pr * millimeter }); posts = append(posts, id + ("post" ~ n)); holes = append(holes, id + ("hole" ~ n)); } }
combine(context, id + "addPosts", boxBody, posts, BooleanOperationType.UNION);
combine(context, id + "drill", boxBody, holes, BooleanOperationType.SUBTRACTION);
block(context, id + "plate", vector(0, 0, H), vector(L, W, H + 2));
opFillet(context, id + "roundLid", { "entities" : qParallelEdges(qCreatedBy(id + "plate", EntityType.EDGE), Z), "radius" : 3 * millimeter });
const lidBody = qBodyType(qCreatedBy(id + "plate", EntityType.BODY), BodyType.SOLID); const o = w + g;
block(context, id + "lip", vector(o, o, H - 6), vector(L - o, W - o, H + 0.5));
block(context, id + "lipIn", vector(o + 2, o + 2, H - 7), vector(L - o - 2, W - o - 2, H));
combine(context, id + "lipCut", qBodyType(qCreatedBy(id + "lip", EntityType.BODY), BodyType.SOLID), [id + "lipIn"], BooleanOperationType.SUBTRACTION);
var adds = [id + "lip"];
for (var i in [0, 1]) { for (var j in [0, 1]) { const n = "ridge" ~ i ~ j; const h = 0.35 + g + 0.3; prism(context, id + n, mid[j] - 12, mid[j] + 12, [[wall[i] + sgn[i] * (g + 0.3), zc - h], [wall[i] + sgn[i] * (g + 0.3), zc + h], [wall[i] - sgn[i] * 0.35, zc]]); adds = append(adds, id + n); } }
combine(context, id + "lidJoin", lidBody, adds, BooleanOperationType.UNION);
fCylinder(context, id + "ledC", { "bottomCenter" : vector(10, W - 10, H - 1) * millimeter, "topCenter" : vector(10, W - 10, H + 3) * millimeter, "radius" : definition.led / 2 });
combine(context, id + "ledCut", lidBody, [id + "ledC"], BooleanOperationType.SUBTRACTION);
setProperty(context, { "entities" : boxBody, "propertyType" : PropertyType.NAME, "value" : "Box" });
setProperty(context, { "entities" : lidBody, "propertyType" : PropertyType.NAME, "value" : "Lid" });
});
