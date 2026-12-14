{
  "schema_version": 1,
  "sources": [
    {
      "id": "visible_human_female_3d_geometry_2022",
      "title": "3D Models of the Visible Human Male and Female — Visible Human Female",
      "url": "https://digitalcommons.du.edu/visiblehuman/1/",
      "doi": "10.56902/COB.vh.2022.1",
      "publication": "Andreassen et al., Scientific Data 10, 34 (2023), DOI 10.1038/s41597-022-01905-2",
      "license": "CC-BY-4.0",
      "license_url": "https://creativecommons.org/licenses/by/4.0/",
      "subject": "female",
      "coordinate_frame": "not yet normalized; verify from metadata before import",
      "units": "not yet normalized; verify from metadata before import",
      "available_assets": {
        "final_3d_stl_models": {
          "archive_size_mb": 87.8,
          "extracted_size_mb": 117.0,
          "download_page_label": "Final 3D STL Models",
          "scope": "right or left lower-extremity model sets"
        },
        "smoothed_3d_stl_models": {
          "archive_size_mb": 173.0,
          "extracted_size_mb": 601.0,
          "download_page_label": "Smoothed 3D STL Models",
          "scope": "right or left lower-extremity model sets"
        }
      },
      "verified_anatomical_coverage": {
        "fibula_left": true,
        "fibula_right": true,
        "radius_left": false,
        "radius_right": false,
        "ulna_left": false,
        "ulna_right": false,
        "scapula_left": false,
        "scapula_right": false
      },
      "additional_content": {
        "lower_extremity_bone_geometries_per_subject": 28,
        "lower_extremity_muscle_geometries_per_subject": 76,
        "ligament_and_cartilage_geometries_per_subject": 24
      },
      "limitations": [
        "This is a female-specific lower-extremity geometry dataset, not a complete-body skeleton.",
        "The listed download page does not provide scapula, radius or ulna geometry.",
        "Do not infer missing upper-limb bones from the lower-extremity dataset.",
        "Do not treat this geometry as already registered to the MHR coordinate frame.",
        "Verify per-archive metadata, file inventory, units, axes, anatomical labels and attribution before use."
      ],
      "integration_policy": {
        "import_as_reference_only": true,
        "preserve_mhr_126": true,
        "runtime_deformation_enabled": false,
        "skin_weights_transfer_allowed": false,
        "require_blender_visual_review": true,
        "require_independent_landmark_validation": true
      }
    },
    {
      "id": "z_anatomy_models_of_human_anatomy",
      "title": "Z-Anatomy — Models of Human Anatomy",
      "url": "https://github.com/Z-Anatomy/Models-of-human-anatomy",
      "license": "CC-BY-SA-4.0",
      "license_url": "https://creativecommons.org/licenses/by-sa/4.0/",
      "subject": "male_reference_model",
      "role": "candidate_source_for_upper_limb_bone_geometry_and_cross_check",
      "limitations": [
        "Share-alike obligations apply to redistributed derivatives.",
        "The model is not a female-specific reference.",
        "Inspect exact asset provenance for embedded third-party components and license exceptions."
      ],
      "integration_policy": {
        "import_as_reference_only": true,
        "preserve_mhr_126": true,
        "runtime_deformation_enabled": false
      }
    },
    {
      "id": "open_anatomy_3d_female",
      "title": "Open Anatomy 3D — female GLB",
      "url": "https://github.com/MervinR07/open-anatomy-3d",
      "license": "CC-BY-4.0",
      "license_url": "https://creativecommons.org/licenses/by/4.0/",
      "subject": "female",
      "role": "female_surface_and_system_visual_reference",
      "limitations": [
        "The published catalog reports 28 skeleton structures, with several grouped structures.",
        "Not a complete individually segmented 206-bone skeleton.",
        "The model is an educational visualization asset, not a medical-grade patient-specific model."
      ],
      "integration_policy": {
        "import_as_reference_only": true,
        "preserve_mhr_126": true,
        "runtime_deformation_enabled": false,
        "require_attribution": true
      }
    }
  ]
}


## Новый кандидат: BoneHub full-body bone dataset (лицензия не подтверждена)

Найден сторонний набор BoneHub Visible Human 3D Models: https://huggingface.co/datasets/BoneHub/visible-human-3d-models. Страница набора заявляет индивидуально размеченные кости всего тела, 142 метки для мужской модели и 143 для женской, с экспортом STL, IGES и STEP. Это потенциально закрывает пробелы по scapula, radius и ulna, которых нет в опубликованном наборе Visible Human Female lower-extremity.

**Критически важно:** это сторонний производный набор, основанный, согласно его описанию, на CT-данных Visible Human и выровненных CT University of Denver. Лицензия исходного датасета CC BY 4.0 автоматически не подтверждает лицензию производного набора. Поэтому статус в реестре установлен как UNVERIFIED. Не скачивать для интеграции, не коммитить геометрию и не использовать в продукте до проверки лицензии, условий распространения, provenance, точной версии, метаданных, единиц и координатной системы.

Также страница сообщает о группировке некоторых меток (фаланги, череп, грудина, крестец/копчик), поэтому цифры 142/143 нельзя трактовать как число отдельных костей без изучения label map.

Источник: https://huggingface.co/datasets/BoneHub/visible-human-3d-models
