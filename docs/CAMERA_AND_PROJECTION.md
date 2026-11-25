# Camera and projection

## Native reference

The installed `common/defines.lua` gives minimum and maximum camera heights of 50 and 3000 and a rotation distance of 800. The installed map and border shaders use a view-projection matrix and a camera-direction vector. The vanilla 1444 lobby was observed at 3440×1440, including the closest Lombardy view around Pavia, Novara, Milan and Cremona. The near view shows foreground enlargement, foreshortening and model perspective. The wider lobby view is substantially closer to overhead.

Ten visible town-center estimates from the close capture were compared with their ground locators in `map/positions.txt`. A north-aligned pinhole fit ignoring height gave about 29.5° vertical field of view, 43.2° tilt from overhead and 51.5 map units eye height. RMS residual was about 70 screen pixels. The locators were estimated from model clusters and the fit skipped native elevation and interface composition. The result supports the scale and direction of the change, with insufficient precision to identify exact native constants.

## Projection and interaction

The real EU4 preview starts in perspective. It uses a 30° vertical lens, a maximum north-facing tilt of 43° and the configured closest elevation as a reference. Tilt eases with logarithmic distance after the configured boundary. At distant zooms the lens looks straight down. The orthographic preview remains available with `P` and can be selected at startup by setting `MERCATOR_CAMERA_ORTHO=1`. Home fits the whole world. The default wheel step is 1.18 and the view retains its existing normalized zoom controls. Switching projection keeps the terrain anchor at the window center. These controls and the distance-to-tilt easing are Mercator implementations.

Terrain and structures use the same OpenGL clip transform and depth buffer. Vector strokes and river endpoints project through the terrain height grid with a small depth bias. The GPU interpolates the eye direction for water reflections. Markers and labels use projected screen anchors. Their placement and glyphs remain screen-space.

Picking intersects the exact two triangles in each traversed height-grid cell. A ray walks only the cells between the highest terrain plane and the ground, checks the nearest triangle, wraps X, and limits Y. Wheeling or dragging keeps the terrain sample at the cursor, with panning constrained at the map's vertical limits. At close zoom the camera raises its aim height if needed to stay above the heightfield on smaller map replacements.

## Validation and open questions

The installed GPU regression checks an Alpine point at zooms 3, 12, 26 and 45. It validates frontmost ray intersections, expected historical IDs and raw framebuffer colors. The test also checks a cursor-anchored wheel step, a Win32 middle-button drag, fullscreen entry and restoration, and picking across the date line at maximum zoom. Water runtime, surface rendering, visibility and the original overhead projection retain their existing regression checks.

Offscreen paired captures record camera mode, pitch and eye height at each framing. The Lombardy reference uses the same estimated world anchor and a 3440×1440 output. Native camera and projection settings remain approximate, with differences in model scale, terrain vertex LOD, projection at other zoom levels, interface composition, and native smoothing. Yaw, clip-plane distances and several native map-view presets remain uncalibrated. [Capture instructions](VISUAL_REGRESSION_TESTS.md).

The close Kerch coast provides a calibrated sea-plane camera for diagnostic captures. It improves the fit across five shore panels and supports matched motion measurements at a 3440×1440 viewport. [Kerch water calibration](KERCH_WATER_CALIBRATION.md).
