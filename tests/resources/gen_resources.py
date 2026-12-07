from dataclasses import dataclass
import shutil

from kpm_helper import Dependency, Package, Repo, Version
import os

generate_repo1 = []
generate_repo2 = []

# Define our packages
class Generatable:
    def __init__(self, id: str, version: Version, dependencies: dict[str, Dependency] = None, category: str = "book", subcategory: str|None = None, icon: bool = False, changelog: bool = False):
        self.id: str = id
        self.version: Version = version
        self.dependencies: dict[str, Dependency] = {}
        if not dependencies is None:
            self.dependencies = dependencies
        self.category = category
        self.subcategory = subcategory
        self.icon = icon
        self.changelog = changelog

    def add_dependency(self, generatable: Generatable, min: Version|None = None, max: Version|None = None):
        self.dependencies[generatable.id] = Dependency(min, max)

package_testsearch = Generatable("testsearch", Version(1, 2, 3))

generate_repo1.append(package_testsearch)
generate_repo2.append(package_testsearch)

generate_repo2.append(Generatable("test_subcat_icon", Version(1, 0, 0), subcategory="subcategory", icon=True))

cyclic_package = Generatable("cyclicpackage", Version(1, 0, 0))
cyclic_dep = Generatable("deppackage1", Version(1, 0, 0))
cyclic_dep2 = Generatable("deppackage2", Version(1, 0, 0))
cyclic_dep3 = Generatable("deppackage3", Version(1, 0, 0))
cyclic_package.add_dependency(cyclic_dep, Version(1, 0, 0), Version(1, 0, 1))
cyclic_dep.add_dependency(cyclic_dep2, Version(1, 0, 0), Version(1, 0, 1))
cyclic_dep2.add_dependency(cyclic_dep3, Version(1, 0, 0), Version(1, 0, 1))
cyclic_dep3.add_dependency(cyclic_package, Version(1, 0, 0), Version(1, 0, 1))
generate_repo1.append(cyclic_package)
generate_repo1.append(cyclic_dep)
generate_repo1.append(cyclic_dep2)
generate_repo1.append(cyclic_dep3)

test_package_manydep_7_8_9 = Generatable(
    "testpackage_manydep",
    Version(7, 8, 9),
    {
        "kpm": Dependency(Version(1, 0, 0)),
        "juno": Dependency(Version(5, 16, 0)),
        "fbink": Dependency(Version(2, 3, 0), Version(2, 3, 1)),
        "testdep": Dependency(None, Version(4, 5, 6))
    }
)
generate_repo1.append(test_package_manydep_7_8_9)

test_package_1_2_3 = Generatable("testpackage", Version(1, 2, 3))
test_package_2_0_0 = Generatable("testpackage", Version(2, 0, 0))
test_package_2_1_0 = Generatable("testpackage", Version(2, 1, 0))
test_package_2_2_0 = Generatable("testpackage", Version(2, 2, 0))
test_dep_1_0_0 = Generatable("testdep", Version(1, 0, 0))
test_package_3_0_0 = Generatable("testpackage", Version(3, 0, 0))
test_dep_1_5_0 = Generatable("testdep", Version(1, 5, 0))
test_package_2_2_0.add_dependency(test_dep_1_0_0)
test_package_3_0_0.add_dependency(test_dep_1_5_0)
generate_repo1.append(test_package_1_2_3)
generate_repo1.append(test_package_2_0_0)
generate_repo1.append(test_package_2_1_0)
generate_repo1.append(test_package_2_2_0)
generate_repo1.append(test_dep_1_0_0)
generate_repo1.append(test_package_3_0_0)
generate_repo1.append(test_dep_1_5_0)
generate_repo1.append(Generatable("testpackage", Version(4294967295, 4294967295, 4294967295)))
generate_repo1.append(Generatable("testpackage", Version(0, 0, 0)))

eviled = Generatable("target_eviled", Version(1, 0, 0))
eviled2 = Generatable("target_eviled", Version(1, 2, 0))
eviled3 = Generatable("target_eviled", Version(1, 2, 3))
eviled4 = Generatable("target_eviled", Version(1, 2, 4))
evil_resolution = Generatable("target_eviled", Version(2, 0, 0))
evilstuff = Generatable("evilstuff", Version(1, 0, 0))
evilstuff.add_dependency(evil_resolution, evil_resolution.version)
evil1 = Generatable("evil1", Version(1,0,0))
evil1.add_dependency(cyclic_dep)
evil1.add_dependency(test_package_1_2_3, Version(1, 2, 3))
evil1.add_dependency(evil_resolution)
evil1.add_dependency(evilstuff)

generate_repo1.append(eviled)
generate_repo1.append(eviled2)
generate_repo1.append(eviled3)
generate_repo1.append(eviled4)
generate_repo1.append(evil_resolution)
generate_repo1.append(evilstuff)
generate_repo1.append(evil1)

backtrack_target1 = Generatable("target_backtrack", Version(1, 0, 0))
backtrack_target2 = Generatable("target_backtrack", Version(2, 0, 0))
backtrack_target3 = Generatable("target_backtrack", Version(3, 0, 0))
backtrack_target4 = Generatable("target_backtrack", Version(4, 0, 0))
backtrack_target5 = Generatable("target_backtrack", Version(5, 0, 0))
backtrack_target6 = Generatable("target_backtrack", Version(6, 0, 0))
backtrack_target7 = Generatable("target_backtrack", Version(7, 0, 0))
backtrack_target8 = Generatable("target_backtrack", Version(8, 0, 0))
backtrack_target9 = Generatable("target_backtrack", Version(9, 0, 0))
backtrack_target10 = Generatable("target_backtrack", Version(10, 0, 0))
backtrack_dep1 = Generatable("backtrack_dep1", Version(1,0,0), { "target_backtrack": Dependency(None, Version(10, 0, 0)) })
backtrack_dep2 = Generatable("backtrack_dep2", Version(1,0,0), { "target_backtrack": Dependency(None, Version(6, 0, 0)) })
backtrack_dep3 = Generatable("backtrack_dep3", Version(1,0,0), { "target_backtrack": Dependency(None, Version(3, 0, 0)) })
backtrack = Generatable("backtrack", Version(1,0,0))
backtrack.add_dependency(backtrack_dep1)
backtrack.add_dependency(backtrack_dep2)
backtrack.add_dependency(backtrack_dep3)

generate_repo1.append(backtrack_target1)
generate_repo1.append(backtrack_target2)
generate_repo1.append(backtrack_target3)
generate_repo1.append(backtrack_target4)
generate_repo1.append(backtrack_target5)
generate_repo1.append(backtrack_target6)
generate_repo1.append(backtrack_target7)
generate_repo1.append(backtrack_target8)
generate_repo1.append(backtrack_target9)
generate_repo1.append(backtrack_target10)
generate_repo1.append(backtrack_dep1)
generate_repo1.append(backtrack_dep2)
generate_repo1.append(backtrack_dep3)
generate_repo1.append(backtrack)

evil2 = Generatable("evil2", Version(1, 0, 0), { "backtrack": Dependency(), "evil1": Dependency() })
generate_repo1.append(evil2)

backtrack_parent = Generatable("backtrack_parent", Version(1, 0, 0))
backtrack_parent.add_dependency(backtrack_dep1)
backtrack_parent.add_dependency(backtrack_dep2)
backtrack_parent.add_dependency(backtrack_dep3)
backtrack_parent2 = Generatable("backtrack_parent2", Version(1,0,0), { "target_backtrack": Dependency(None, Version(1, 0, 1)) })
backtrack2 = Generatable("backtrack2", Version(1, 0, 0))
backtrack2.add_dependency(backtrack_parent)
backtrack2.add_dependency(backtrack_parent2)

generate_repo1.append(backtrack_parent)
generate_repo1.append(backtrack_parent2)
generate_repo1.append(backtrack2)



backtrack3_parent = Generatable("backtrack3_parent", Version(2, 0, 0))
backtrack3_parent.add_dependency(backtrack_target5, Version(5, 0, 0))
backtrack3_parent2 = Generatable("backtrack3_parent", Version(1, 0, 0))
backtrack3_parent2.add_dependency(backtrack_target1, None, Version(5, 0, 0))
backtrack3_trigger = Generatable("backtrack3_trigger", Version(1, 0, 0))
backtrack3_trigger.add_dependency(backtrack_target1, None, Version(4, 0, 0))
backtrack3 = Generatable("backtrack3", Version(1, 0, 0), { "backtrack3_parent": Dependency(), "backtrack3_trigger": Dependency() })

generate_repo1.append(backtrack3_parent)
generate_repo1.append(backtrack3_parent2)
generate_repo1.append(backtrack3_trigger)
generate_repo1.append(backtrack3)

evil3 = Generatable("evil3", Version(1, 0, 0))
evil3.add_dependency(evil1)
evil3.add_dependency(evil2)
evil3.add_dependency(backtrack3)
generate_repo1.append(evil3)



dir = os.path.dirname(__file__)
src_dir = os.path.join(dir, "test_repo_src")
repo_dir = os.path.join(dir, "test_repo")
shutil.rmtree(src_dir, ignore_errors=True)
shutil.rmtree(repo_dir, ignore_errors=True)
os.makedirs(src_dir, exist_ok=True)
os.makedirs(repo_dir, exist_ok=True)

def add_to_repo(gen: Generatable, repo: Repo):
    print(f"Generating {gen.id}_{gen.version}")
    package_dir = os.path.join(src_dir, f"{gen.id}_{gen.version}")
    os.makedirs(package_dir, exist_ok=True)
    package = Package(
        gen.id,
        f"{gen.id} Name",
        f"{gen.id} Author",
        f"{gen.id} Description",
        gen.category,
        gen.subcategory,
        gen.version,
        gen.dependencies,
        ["kindlehf", "kindlepw2"]
    )
    package.write_manifest(package_dir)

    with open(os.path.join(package_dir, "install.sh"), 'w') as file:
        file.write(f"#!/bin/sh\necho \"Hello from {gen.id} @ {gen.version} ($1)\"")
    with open(os.path.join(package_dir, "uninstall.sh"), 'w') as file:
        file.write(f"#!/bin/sh\necho \"Goodbye from {gen.id} @ {gen.version} ($1)\"")
    with open(os.path.join(package_dir, "launch.sh"), 'w') as file:
        file.write(f"#!/bin/sh\necho \"Launch from {gen.id} @ {gen.version} ($1)\"")
    with open(os.path.join(package_dir, "startup.sh"), 'w') as file:
        file.write(f"#!/bin/sh\necho \"Startup from {gen.id} @ {gen.version} ($1)\"")
    if gen.icon:
        with open(os.path.join(package_dir, "icon.png"), 'w') as file:
            file.write("ICON!")
    if gen.changelog:
        with open(os.path.join(package_dir, "changelog.md"), 'w') as file:
            file.write("CHANGELOG!")

    out_pkg_path = os.path.join(src_dir, f"{gen.id}_{gen.version}.kpkg")
    with open(out_pkg_path, 'w+b') as file:
        package.pack(5, package_dir, file)
        file.seek(0)
        repo.add_from_file(file, True)

repo1 = Repo(
    os.path.join(dir, "test_repo"),
    3,
    "testrepo",
    "Test Repo",
    "Test Description",
    []
)

repo2 = Repo(
    os.path.join(dir, "test_repo2"),
    3,
    "testrepo2",
    "Test Repo 2",
    "Test Description 2",
    []
)

for gen in generate_repo1:
    add_to_repo(gen, repo1)

for gen in generate_repo2:
    add_to_repo(gen, repo2)

for repo in [repo1, repo2]:
    for package in repo.packages:
        for artifact in package.artifacts:
            artifact.supported_platforms.append("x86_64")

repo1.write_manifest(os.path.join(dir, "test_repo", "manifest.json"))
repo2.write_manifest(os.path.join(dir, "test_repo2", "manifest.json"))