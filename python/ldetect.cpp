#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <concepts>
#include <exception>
#include <limits>
#include <memory>
#include <new>
#include <string_view>

#include "dmi.h"
#include "hid.h"
#include "pci.h"
#include "usb.h"

namespace {
struct decref {
    void operator()(PyObject *value) const { Py_DECREF(value); }
};
using owned = std::unique_ptr<PyObject, decref>;

PyObject *to_python(std::string_view value) {
    return PyUnicode_DecodeUTF8(value.data(), value.size(), "surrogateescape");
}

PyObject *to_python(std::integral auto value) {
    return PyLong_FromUnsignedLong(value);
}

PyObject *to_python(bool value) {
    return PyBool_FromLong(value);
}

bool field(PyObject *dict, const char *key, const auto &value) {
    owned object(to_python(value));
    return object && PyDict_SetItemString(dict, key, object.get()) == 0;
}

bool basic_fields(PyObject *dict, const auto &entry) {
    std::string_view driver = "unknown";
    if (!entry.module.empty())
        driver = entry.module;
    else if (!entry.kmodules.empty())
        driver = entry.kmodules.front();
    return field(dict, "driver", driver)
        && field(dict, "description", entry.text);
}

bool fields(PyObject *dict, const ldetect::entry &entry) {
    return basic_fields(dict, entry);
}

bool bus_fields(PyObject *dict, const ldetect::pciusbEntry &entry) {
    return basic_fields(dict, entry)
        && field(dict, "vendor", entry.vendor)
        && field(dict, "subvendor", entry.subvendor)
        && field(dict, "id", entry.device)
        && field(dict, "subid", entry.subdevice)
        && field(dict, "card", entry.card)
        && field(dict, "pci_bus", entry.bus)
        && field(dict, "pci_device", entry.pciusb_device);
}

bool fields(PyObject *dict, const ldetect::pciEntry &entry) {
    return bus_fields(dict, entry)
        && field(dict, "pci_domain", entry.pci_domain)
        && field(dict, "pci_function", entry.pci_function)
        && field(dict, "pci_revision", entry.pci_revision)
        && field(dict, "is_pciexpress", entry.is_pciexpress)
        && field(dict, "nice_media_type", entry.class_type)
        && field(dict, "media_type", ldetect::pci_class2text(entry.class_id));
}

bool fields(PyObject *dict, const ldetect::usbEntry &entry) {
    auto names = ldetect::usb_class2text(entry.class_id);
    return bus_fields(dict, entry)
        && field(dict, "usb_port", entry.usb_port)
        && field(dict, "media_type", names.class_text + "|" + names.sub_text + "|" + names.prot_text);
}

template<class Bus>
PyObject *probe(PyObject *) {
    Bus bus;
    bus.probe();
    if (bus.size() > static_cast<std::size_t>(PY_SSIZE_T_MAX))
        return PyErr_NoMemory();
    const auto count = static_cast<Py_ssize_t>(bus.size());
    owned result(PyList_New(count));
    if (!result) return nullptr;
    for (Py_ssize_t i = 0; i < count; ++i) {
        owned item(PyDict_New());
        if (!item || !fields(item.get(), bus[i]))
            return nullptr;
        PyList_SET_ITEM(result.get(), i, item.release());
    }
    return result.release();
}

template<class T>
bool parse_id(PyObject *arg, T &out) {
    unsigned long value = PyLong_AsUnsignedLong(arg);
    if (PyErr_Occurred()) return false;
    if (value > std::numeric_limits<T>::max()) {
        PyErr_SetString(PyExc_OverflowError, "hardware ID is out of range");
        return false;
    }
    out = static_cast<T>(value);
    return true;
}

PyObject *pci_description(PyObject *args) {
    PyObject *vendor_arg, *device_arg;
    if (!PyArg_UnpackTuple(args, "get_pci_description", 2, 2, &vendor_arg, &device_arg))
        return nullptr;
    uint16_t vendor, device;
    if (!parse_id(vendor_arg, vendor) || !parse_id(device_arg, device)) return nullptr;
    ldetect::pci pci;
    return to_python(pci.getDescription(vendor, device));
}

PyObject *usb_class(PyObject *arg) {
    uint32_t id;
    if (!parse_id(arg, id)) return nullptr;
    auto names = ldetect::usb_class2text(id);
    owned cls(to_python(names.class_text));
    if (!cls) return nullptr;
    owned sub(to_python(names.sub_text));
    if (!sub) return nullptr;
    owned protocol(to_python(names.prot_text));
    if (!protocol) return nullptr;
    return PyTuple_Pack(3, cls.get(), sub.get(), protocol.get());
}

// No C++ exception may cross the interpreter's C call boundary.
template<auto function>
PyObject *invoke(PyObject *, PyObject *arg) {
    try {
        return function(arg);
    } catch (const std::bad_alloc &) {
        return PyErr_NoMemory();
    } catch (const std::exception &error) {
        PyErr_SetString(PyExc_RuntimeError, error.what());
    } catch (...) {
        PyErr_SetString(PyExc_RuntimeError, "unknown libldetect error");
    }
    return nullptr;
}

PyMethodDef methods[] = {
    {"pci_probe", invoke<probe<ldetect::pci>>, METH_NOARGS, "List PCI devices."},
    {"usb_probe", invoke<probe<ldetect::usb>>, METH_NOARGS, "List USB devices."},
    {"dmi_probe", invoke<probe<ldetect::dmi>>, METH_NOARGS, "List matching DMI entries."},
    {"hid_probe", invoke<probe<ldetect::hid>>, METH_NOARGS, "List HID devices."},
    {"get_pci_description", invoke<pci_description>, METH_VARARGS, "Look up a PCI vendor and device ID."},
    {"usb_class2text", invoke<usb_class>, METH_O, "Return USB class, subclass and protocol names."},
    {}
};

PyModuleDef module = {
    PyModuleDef_HEAD_INIT, "ldetect", "Linux hardware detection for DrakX.", 0, methods,
    nullptr, nullptr, nullptr, nullptr
};
} // namespace

PyMODINIT_FUNC PyInit_ldetect() {
    return PyModule_Create(&module);
}
