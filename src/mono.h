#pragma once
#include <windows.h>
#include <cstdint>

// Mono embedding API. Loaded dynamically from the game's mono.dll so the
// injector never links against a Mono import library.
typedef void* MonoDomain;
typedef void* MonoAssembly;
typedef void* MonoImage;
typedef void* MonoClass;
typedef void* MonoMethod;
typedef void* MonoObject;
typedef void* MonoThread;

typedef MonoDomain  (*fn_mono_get_root_domain)(void);
typedef MonoThread  (*fn_mono_thread_attach)(MonoDomain);
typedef MonoAssembly(*fn_mono_domain_assembly_open)(MonoDomain, const char*);
typedef MonoImage*  (*fn_mono_assembly_get_image)(MonoAssembly);
typedef const char* (*fn_mono_image_get_name)(MonoImage);
typedef void        (*fn_mono_assembly_foreach)(void (*)(MonoAssembly*, void*), void*);
typedef MonoClass*  (*fn_mono_class_from_name)(MonoImage*, const char*, const char*);
typedef MonoMethod* (*fn_mono_class_get_method_from_name)(MonoClass*, const char*, int);
typedef MonoObject* (*fn_mono_runtime_invoke)(MonoMethod*, void*, void**, void**);
typedef MonoObject* (*fn_mono_object_from_pointer)(void*, MonoClass*);
typedef MonoClass*  (*fn_mono_object_get_class)(MonoObject*);
typedef const char* (*fn_mono_class_get_name)(MonoClass*);
typedef const char* (*fn_mono_class_get_namespace)(MonoClass*);
typedef char*       (*fn_mono_string_to_utf8)(MonoObject*);
typedef MonoObject* (*fn_mono_object_to_string)(MonoObject*, MonoObject**);
typedef MonoMethod* (*fn_mono_object_get_virtual_method)(MonoObject*, MonoMethod*);
typedef const char* (*fn_mono_method_get_name)(MonoMethod*);
typedef MonoClass*  (*fn_mono_method_get_class)(MonoMethod*);
typedef MonoClass*  (*fn_mono_class_get_parent)(MonoClass*);
typedef uint32_t    (*fn_mono_method_get_token)(MonoMethod*);
typedef void*       (*fn_mono_class_get_field_from_name)(MonoClass*, const char*);
typedef MonoObject* (*fn_mono_field_get_value_object)(MonoDomain, void*, MonoObject*);
typedef void        (*fn_mono_field_set_value)(MonoObject*, void*, void*);
typedef void        (*fn_mono_field_get_value)(MonoObject*, void*, void*);
typedef void*       (*fn_mono_class_vtable)(MonoDomain*, MonoClass*);
typedef void*       (*fn_mono_vtable_get_static_field_data)(void*);
typedef uint32_t    (*fn_mono_field_get_offset)(void*);

struct MonoApi {
    HMODULE dll = nullptr;
    fn_mono_get_root_domain get_root_domain = nullptr;
    fn_mono_thread_attach thread_attach = nullptr;
    fn_mono_domain_assembly_open domain_assembly_open = nullptr;
    fn_mono_assembly_get_image assembly_get_image = nullptr;
    fn_mono_image_get_name image_get_name = nullptr;
    fn_mono_assembly_foreach assembly_foreach = nullptr;
    fn_mono_class_from_name class_from_name = nullptr;
    fn_mono_class_get_method_from_name class_get_method_from_name = nullptr;
    fn_mono_runtime_invoke runtime_invoke = nullptr;
    fn_mono_object_from_pointer object_from_pointer = nullptr;
    fn_mono_object_get_class object_get_class = nullptr;
    fn_mono_class_get_name class_get_name = nullptr;
    fn_mono_class_get_namespace class_get_namespace = nullptr;
    fn_mono_string_to_utf8 string_to_utf8 = nullptr;
    fn_mono_object_to_string object_to_string = nullptr;
    fn_mono_object_get_virtual_method object_get_virtual_method = nullptr;
    fn_mono_method_get_name method_get_name = nullptr;
    fn_mono_method_get_class method_get_class = nullptr;
    fn_mono_class_get_parent class_get_parent = nullptr;
    fn_mono_method_get_token method_get_token = nullptr;
    fn_mono_class_get_field_from_name class_get_field_from_name = nullptr;
    fn_mono_field_get_value_object field_get_value_object = nullptr;
    fn_mono_field_set_value field_set_value = nullptr;
    fn_mono_field_get_value field_get_value = nullptr;
    fn_mono_class_vtable class_vtable = nullptr;
    fn_mono_vtable_get_static_field_data vtable_get_static_field_data = nullptr;
    fn_mono_field_get_offset field_get_offset = nullptr;

    template <typename T>
    T sym(const char* name) {
        return reinterpret_cast<T>(GetProcAddress(dll, name));
    }

    bool load() {
        dll = GetModuleHandleW(L"mono.dll");
        if (!dll)
            dll = GetModuleHandleW(L"mono-2.0-bdwgc.dll");
        if (!dll) return false;

        get_root_domain          = sym<fn_mono_get_root_domain>("mono_get_root_domain");
        thread_attach            = sym<fn_mono_thread_attach>("mono_thread_attach");
        domain_assembly_open     = sym<fn_mono_domain_assembly_open>("mono_domain_assembly_open");
        assembly_get_image       = sym<fn_mono_assembly_get_image>("mono_assembly_get_image");
        image_get_name           = sym<fn_mono_image_get_name>("mono_image_get_name");
        assembly_foreach         = sym<fn_mono_assembly_foreach>("mono_assembly_foreach");
        class_from_name          = sym<fn_mono_class_from_name>("mono_class_from_name");
        class_get_method_from_name = sym<fn_mono_class_get_method_from_name>("mono_class_get_method_from_name");
        runtime_invoke           = sym<fn_mono_runtime_invoke>("mono_runtime_invoke");
        object_from_pointer      = sym<fn_mono_object_from_pointer>("mono_object_from_pointer");
        object_get_class         = sym<fn_mono_object_get_class>("mono_object_get_class");
        class_get_name           = sym<fn_mono_class_get_name>("mono_class_get_name");
        class_get_namespace      = sym<fn_mono_class_get_namespace>("mono_class_get_namespace");
        string_to_utf8           = sym<fn_mono_string_to_utf8>("mono_string_to_utf8");
        object_to_string         = sym<fn_mono_object_to_string>("mono_object_to_string");
        object_get_virtual_method = sym<fn_mono_object_get_virtual_method>("mono_object_get_virtual_method");
        method_get_name          = sym<fn_mono_method_get_name>("mono_method_get_name");
        method_get_class         = sym<fn_mono_method_get_class>("mono_method_get_class");
        class_get_parent         = sym<fn_mono_class_get_parent>("mono_class_get_parent");
        method_get_token         = sym<fn_mono_method_get_token>("mono_method_get_token");
        class_get_field_from_name = sym<fn_mono_class_get_field_from_name>("mono_class_get_field_from_name");
        field_get_value_object   = sym<fn_mono_field_get_value_object>("mono_field_get_value_object");
        field_set_value          = sym<fn_mono_field_set_value>("mono_field_set_value");
        field_get_value          = sym<fn_mono_field_get_value>("mono_field_get_value");
        class_vtable             = sym<fn_mono_class_vtable>("mono_class_vtable");
        vtable_get_static_field_data = sym<fn_mono_vtable_get_static_field_data>("mono_vtable_get_static_field_data");
        field_get_offset         = sym<fn_mono_field_get_offset>("mono_field_get_offset");

        return get_root_domain && thread_attach && domain_assembly_open &&
               assembly_get_image && class_from_name && class_get_method_from_name &&
               runtime_invoke;
    }
};
