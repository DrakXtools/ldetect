use ExtUtils::MakeMaker;

$CC = $ENV{CXX} || 'g++';
$libs = '-L.. -lldetect';

WriteMakefile(
    NAME		=> 'LDetect',
    VERSION_FROM	=> 'LDetect.pm',
    OPTIMIZE		=> '-Os',
    OBJECT		=> "LDetect.o ",
    depend              => {
        'LDetect$(OBJ_EXT)' => join(' ', map { "../$_" } qw(
            dmi.h hid.h pci.h usb.h interface.h libldetect.h pciusb.h usbnames.h
        )),
    },
    CC			=> $CC,
    LD			=> $CC,
    XSOPT		=> '-C++',
    INC			=> '-I..',
    LIBS		=> [$libs],
    DEFINE		=> ($ENV{CXXSTD} || '-std=gnu++26'),
);
