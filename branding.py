from pathlib import Path
import re
import shutil
import sys
import xml.etree.ElementTree as ET


def main():
    prefix = Path(sys.argv[1])
    source_directory = Path(__file__).resolve().parent
    renamed_desktop = prefix / "share/applications/org.kde.kalgebra.Local.desktop"
    is_final_export = renamed_desktop.exists()
    application_id = "org.kde.kalgebra.Local" if is_final_export else "org.kde.kalgebra"

    desktop_file = prefix / "share/applications" / f"{application_id}.desktop"
    desktop_contents = re.sub(
        r"^Name(?:\[[^\]]+\])?=.*$",
        lambda match: match.group(0).split("=")[0] + "=KAlgebra+",
        desktop_file.read_text(),
        flags=re.MULTILINE,
    )
    temporary_desktop = desktop_file.with_suffix(".tmp")
    temporary_desktop.write_text(desktop_contents)
    temporary_desktop.chmod(0o755)
    temporary_desktop.replace(desktop_file)

    metadata_name = (
        "org.kde.kalgebra.Local.metainfo.xml"
        if is_final_export
        else "org.kde.kalgebra.appdata.xml"
    )
    metadata_file = prefix / "share/metainfo" / metadata_name
    metadata = ET.parse(metadata_file)
    for name in metadata.getroot().findall("name"):
        name.text = "KAlgebra+"

    temporary_metadata = metadata_file.with_suffix(".tmp")
    metadata.write(temporary_metadata, encoding="utf-8", xml_declaration=True)
    temporary_metadata.replace(metadata_file)

    icon_directory = prefix / "share/icons/hicolor"
    for icon_file in icon_directory.glob("*/apps/*"):
        if icon_file.name.startswith(("kalgebra.", "org.kde.kalgebra.Local.")):
            icon_file.unlink()

    icon_name = "org.kde.kalgebra.Local.svg" if is_final_export else "kalgebra.svg"
    target_icon = icon_directory / "scalable/apps" / icon_name
    target_icon.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source_directory / "kalgebra-plus.svg", target_icon)


if __name__ == "__main__":
    main()
