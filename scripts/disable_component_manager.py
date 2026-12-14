# This project uses no managed (remote) components, so disable the IDF
# component manager. The default manager would import the idf-component-manager
# Python package, which is not installed in PlatformIO's environment (its
# auto-install step trips on brew-managed packages in PlatformIO's venv).
#
# We set the environment variable here, in the SCons process, rather than in
# CMakeLists.txt: the CMake configure is spawned as a subprocess that inherits
# this process's environment, so this reliably reaches project.cmake.
import os

os.environ["IDF_COMPONENT_MANAGER"] = "0"
