# Makes the small ONNX models of the tests (test_services.cc): python make_models.py (needs onnx; the tests only need onnxruntime)
import json
import numpy as np
import onnx
from onnx import helper, TensorProto, numpy_helper

def save(graph, name, meta=None):
    m = helper.make_model(graph, opset_imports=[helper.make_opsetid("", 13)], producer_name="fasthazard-tests")
    m.ir_version = 8
    for k, v in (meta or {}).items():
        p = m.metadata_props.add()
        p.key = k
        p.value = json.dumps(v)
    onnx.checker.check_model(m)
    onnx.save(m, name)

# segmentation of 3 bands into 2 classes (Deepness metadata): class 1 where band 1 > band 2; scores 10 * (b1 - b2)
w = np.zeros((2, 3, 1, 1), np.float32)
w[1, 0], w[1, 1], w[0, 0], w[0, 1] = 10, -10, -10, 10
g = helper.make_graph([helper.make_node("Conv", ["x", "w"], ["y"], kernel_shape=[1, 1])], "seg",
                      [helper.make_tensor_value_info("x", TensorProto.FLOAT, ["n", 3, "h", "w"])],
                      [helper.make_tensor_value_info("y", TensorProto.FLOAT, ["n", 2, "h", "w"])],
                      [numpy_helper.from_array(w, "w")])
save(g, "seg_deepness.onnx", {"model_type": "Segmentor", "class_names": {"0": "dry", "1": "wet"}, "resolution": 1000,
                              "tiles_size": 32, "tiles_overlap": 25, "standardization_mean": [0, 0, 0], "standardization_std": [1, 1, 1]})

# super resolution x2 of one band, tiles fixed at 16 x 16 (nearest neighbour)
sc = numpy_helper.from_array(np.array([1, 1, 2, 2], np.float32), "scales")
g = helper.make_graph([helper.make_node("Resize", ["x", "", "scales"], ["y"], mode="nearest")], "sr",
                      [helper.make_tensor_value_info("x", TensorProto.FLOAT, [1, 1, 16, 16])],
                      [helper.make_tensor_value_info("y", TensorProto.FLOAT, [1, 1, 32, 32])], [sc])
save(g, "sr_x2.onnx")

# classification of scenes: tiles of 8 x 8 of 2 bands, the class of the larger mean
g = helper.make_graph([helper.make_node("GlobalAveragePool", ["x"], ["p"]), helper.make_node("Flatten", ["p"], ["y"])], "scene",
                      [helper.make_tensor_value_info("x", TensorProto.FLOAT, ["n", 2, 8, 8])],
                      [helper.make_tensor_value_info("y", TensorProto.FLOAT, ["n", 2])])
save(g, "scene_8.onnx")

# object detection (YOLO v5/v7 rows: cx cy w h objectness class), tiles fixed at 32 x 32: two overlapping boxes and a weak one
boxes = numpy_helper.from_array(np.array([[[10, 10, 6, 6, 0.9, 1.0], [11, 10, 6, 6, 0.8, 1.0], [25, 25, 4, 4, 0.2, 1.0]]], np.float32), "boxes")
zero = numpy_helper.from_array(np.array(0.0, np.float32), "zero")
g = helper.make_graph([helper.make_node("ReduceSum", ["x"], ["s"], keepdims=0), helper.make_node("Mul", ["s", "zero"], ["z"]),
                       helper.make_node("Add", ["boxes", "z"], ["y"])], "detect",
                      [helper.make_tensor_value_info("x", TensorProto.FLOAT, [1, 3, 32, 32])],
                      [helper.make_tensor_value_info("y", TensorProto.FLOAT, [1, 3, 6])], [boxes, zero])
save(g, "detect_32.onnx", {"model_type": "Detector", "class_names": {"0": "plane"}, "det_conf": 0.5, "det_iou_thresh": 0.4})
