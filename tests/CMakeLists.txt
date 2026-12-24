foreach(name smoke_test bytes_test framing_test decode_book_test decode_admin_test
             decode_trade_test dispatch_test malformed_test encode_test synthetic_test stream_test census_test
             book_test volume_test differential_test
             validate_test
             bench_test
             order_table_test levels_test allocation_test fast_book_test)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE itch itch_options)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
target_include_directories(encode_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(synthetic_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(stream_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(census_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(book_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(volume_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(differential_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(validate_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(bench_test PRIVATE ${PROJECT_SOURCE_DIR}/tools ${PROJECT_SOURCE_DIR}/bench)
target_include_directories(order_table_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(allocation_test PRIVATE ${PROJECT_SOURCE_DIR}/tools ${PROJECT_SOURCE_DIR}/bench)
target_include_directories(fast_book_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
target_include_directories(levels_test PRIVATE ${PROJECT_SOURCE_DIR}/tools)
