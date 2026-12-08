#pragma once

#include <array>

#include "hex.hpp"

// One hand written message per type, used by the decode tests, the malformed input test and the
// fuzzer seeds. Layout: type, locate, tracking, timestamp, then the body in spec order. No two
// fields of a fixture share a value, so a swapped offset can't pass.
namespace golden {

inline const Bytes event = hex("53 1234 5678 010203040506 51");
inline const Bytes directory = hex(
    "52 1234 5678 010203040506 5a565a5a54202020 47 44 31323334 4e 43 5859 50 4d 4b 32 4a "
    "41424344 57");
inline const Bytes action = hex("48 1234 5678 010203040506 5a565a5a54202020 54 52 4c554450");
inline const Bytes reg_sho = hex("59 1234 5678 010203040506 5a565a5a54202020 31");
inline const Bytes participant = hex(
    "4c 1234 5678 010203040506 51575254 5a565a5a54202020 59 4e 41");
inline const Bytes decline = hex(
    "56 1234 5678 010203040506 1112131415161718 2122232425262728 3132333435363738");
inline const Bytes breach = hex("57 1234 5678 010203040506 32");
inline const Bytes ipo = hex("4b 1234 5678 010203040506 5a565a5a54202020 31323334 41 41424344");
inline const Bytes add = hex(
    "41 1234 5678 010203040506 1112131415161718 53 31323334 5a565a5a54202020 41424344");
inline const Bytes add_mpid = hex(
    "46 1234 5678 010203040506 1112131415161718 53 31323334 5a565a5a54202020 41424344 51575254");
inline const Bytes executed = hex(
    "45 1234 5678 010203040506 1112131415161718 31323334 5152535455565758");
inline const Bytes executed_price = hex(
    "43 1234 5678 010203040506 1112131415161718 31323334 5152535455565758 4e 61626364");
inline const Bytes cancel = hex("58 1234 5678 010203040506 1112131415161718 31323334");
inline const Bytes erase = hex("44 1234 5678 010203040506 1112131415161718");
inline const Bytes replace = hex(
    "55 1234 5678 010203040506 1112131415161718 2122232425262728 31323334 41424344");
inline const Bytes trade = hex(
    "50 1234 5678 010203040506 1112131415161718 53 31323334 5a565a5a54202020 41424344 "
    "5152535455565758");
inline const Bytes cross = hex(
    "51 1234 5678 010203040506 2122232425262728 5a565a5a54202020 41424344 5152535455565758 4f");
inline const Bytes broken = hex("42 1234 5678 010203040506 5152535455565758");
inline const Bytes imbalance = hex(
    "49 1234 5678 010203040506 1112131415161718 2122232425262728 42 5a565a5a54202020 "
    "41424344 51525354 61626364 43 4c");
inline const Bytes collar = hex(
    "4a 1234 5678 010203040506 5a565a5a54202020 41424344 51525354 61626364 31323334");
inline const Bytes halt = hex("68 1234 5678 010203040506 5a565a5a54202020 51 48");
inline const Bytes retail = hex("4e 1234 5678 010203040506 5a565a5a54202020 41");
inline const Bytes listing = hex(
    "4f 1234 5678 010203040506 5a565a5a54202020 59 41424344 51525354 61626364 "
    "1112131415161718 71727374 21222324");

inline const std::array all{&event, &directory, &action, &reg_sho, &participant, &decline, &breach, &ipo, &add, &add_mpid, &executed, &executed_price, &cancel, &erase, &replace, &trade, &cross, &broken, &imbalance, &collar, &halt, &retail, &listing};

}  // namespace golden
