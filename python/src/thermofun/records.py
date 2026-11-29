# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

"""Builders of v2 records (the C++ class RecordBuilder).

    from thermofun import records as rec

    quartz = (rec.substance("Quartz", formula="SiO2", aggregate_state="crystal", class_="component")
                 .standard_state(G=-856288, H=-910700, S=41.46, Cp=44.6, V="22.688 cm3/mol")
                 .method("CpIntegration", segments=[dict(t_min=298.15, t_max=844, a0=44.6, a1=0.0378, a2=-1.0e6)])
                 .method("MurnaghanHP98", alpha0=1.24e-5, kappa0="730 kbar"))
    problems = quartz.check()   # the reader and validate() on this record, now
    database.addSubstance(quartz.to_json())

A value is a number, a text "number unit", or a dictionary {value, unit, uncertainty}: the same forms as in a file.
The builders write ordinary v2 records; the reader checks them.

Templates (C++: ThermoFun/RecordTemplates.h): catalog() lists them, template(name) gives the YAML text of a whole file or of one
record, with a placeholder <...> for each value to give; tf.methods.template(id) gives one method. A text with a placeholder
left is refused when it is read (V2-TPL-001).
"""

from thermofun import PyThermoFun as _tf
from thermofun.PyThermoFun import RecordBuilder

substance = RecordBuilder.substance
reaction = RecordBuilder.reaction
element = RecordBuilder.element


def _row(info):
    return {"name": info.name, "summary": info.summary, "kind": info.kind, "source": info.source}


def catalog(name=None):
    """The record templates, a row each (name, summary, kind, source); with a name, its row. Your own templates are the YAML
    files in the folder `records` of a folder of THERMOFUN_TEMPLATE_PATH."""
    if name is not None:
        return _row(_tf.recordTemplateCatalog(name))
    return [_row(info) for info in _tf.recordTemplateCatalog()]


def template(name):
    """The YAML text of a record template. Save it to a file, replace each <...>, and read it with tf.Database(file)."""
    return _tf.recordTemplate(name)


__all__ = ["RecordBuilder", "substance", "reaction", "element", "catalog", "template"]
