# Object recognition model for AI follow

- `nanodet_m.param`, `nanodet_m.bin`: NanoDet-m, trained on the COCO data set (80 object classes),
  in ncnn format. Original model: https://github.com/RangiLyu/nanodet (Apache License 2.0). The ncnn
  files are from https://github.com/nihui/ncnn-assets/tree/master/models.
- Run with ncnn, https://github.com/Tencent/ncnn (BSD 3-Clause License).

The files are built into the app only when ncnn is available at build time (`DHAKSHA_NCNN_DIR`);
see `tools/dhaksha/build_ncnn.sh` and `src/Dhaksha/Camera/CMakeLists.txt`.
