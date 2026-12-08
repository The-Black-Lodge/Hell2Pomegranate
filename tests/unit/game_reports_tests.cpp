// Replacing a method of a game class (ADR 0008), with test classes that are made here.
#include "test.hpp"

#include "game_reports.h"

#include <objc/message.h>

using namespace h2test;

namespace
{
	int g_calls = 0;

	id original_class_method(id self, SEL)
	{
		g_calls += 1;
		return self;
	}

	id original_instance_method(id self, SEL)
	{
		g_calls += 10;
		return self;
	}

	id replacement(id self, SEL)
	{
		g_calls += 100;
		return self;
	}

	// A class "name" (subclass of NSObject) with +start and -report, and a subclass "name_sub" with no methods.
	Class make_classes(const char* name, const char* sub_name)
	{
		Class cls = objc_allocateClassPair(objc_getClass("NSObject"), name, 0);
		class_addMethod(object_getClass((id)cls), sel_registerName("start"), (IMP)original_class_method, "@@:");
		class_addMethod(cls, sel_registerName("report"), (IMP)original_instance_method, "@@:");
		objc_registerClassPair(cls);
		Class sub = objc_allocateClassPair(cls, sub_name, 0);
		objc_registerClassPair(sub);
		return cls;
	}

	void send(id target, const char* selector)
	{
		reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(target, sel_registerName(selector));
	}
} // namespace

TEST("a class method and an instance method of a class are replaced")
{
	Class cls = make_classes("H2TestReports", "H2TestReportsSub");
	CHECK(h2_replace_own_method("H2TestReports", 1, "start", (IMP)replacement) == 1);
	CHECK(h2_replace_own_method("H2TestReports", 0, "report", (IMP)replacement) == 1);
	g_calls = 0;
	send((id)cls, "start");
	CHECK(g_calls == 100);
	id object = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)((id)cls, sel_registerName("new"));
	g_calls   = 0;
	send(object, "report");
	CHECK(g_calls == 100);
	send(object, "release");
}

TEST("a method that a class does not have is not replaced, and the superclass does not change")
{
	Class cls = make_classes("H2TestReports2", "H2TestReports2Sub");
	// The subclass only gets +start from its superclass.
	CHECK(h2_replace_own_method("H2TestReports2Sub", 1, "start", (IMP)replacement) == 0);
	// +start is a class method, not an instance method.
	CHECK(h2_replace_own_method("H2TestReports2", 0, "start", (IMP)replacement) == 0);
	CHECK(h2_replace_own_method("H2TestReports2", 1, "missing", (IMP)replacement) == 0);
	CHECK(h2_replace_own_method("H2TestNoSuchClass", 1, "start", (IMP)replacement) == 0);
	CHECK(h2_replace_own_method("H2TestReports2", 1, "start", nullptr) == 0);
	g_calls = 0;
	send((id)cls, "start");
	CHECK(g_calls == 1);
}
