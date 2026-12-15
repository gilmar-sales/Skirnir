#pragma once

// Types shared by the test executable and the probe module. Each module
// instantiates its own copy of the Skirnir templates for these types; the
// cross-module tests check that the ids they produce still agree.

class ProbeService
{
};

template <typename T>
class ProbeRepository
{
};

class ProbeExtension
{
};
